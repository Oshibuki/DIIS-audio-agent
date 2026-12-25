#include "pipewire_device_backend.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/raw.h>
#include <spa/param/audio/raw-utils.h>
#include <spa/param/format-utils.h>
#include <spa/utils/dict.h>
#include <spa/utils/string.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "constants.h"

namespace diis::audio {
namespace {

std::uint64_t steady_clock_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

void init_pipewire_once() {
  static std::once_flag flag;
  std::call_once(flag, [] { pw_init(nullptr, nullptr); });
}

const char* dict_get(const spa_dict* props, const char* key) {
  return props ? spa_dict_lookup(props, key) : nullptr;
}

}  // namespace

struct PipeWireDeviceBackend::Impl {
  struct PendingFrame {
    std::array<std::uint8_t, kMaxPayloadBytes> bytes{};
    std::size_t len = 0;
    std::uint64_t ts_ns = 0;
    bool discontinuity = false;
  };

  explicit Impl(PipeWireBackendConfig cfg) : config(std::move(cfg)) {}

  // --- PipeWire objects (owned, loop thread) ---
  pw_thread_loop* loop = nullptr;
  pw_context* context = nullptr;
  pw_core* core = nullptr;
  pw_registry* registry = nullptr;
  pw_stream* stream = nullptr;
  spa_hook registry_listener{};
  spa_hook stream_listener{};

  // --- Shared state (guarded by mu) ---
  mutable std::mutex mu;
  DeviceState state = DeviceState::Closed;
  std::uint64_t generation = 0;
  std::uint64_t xrun_count = 0;
  std::uint64_t reconnect_count = 0;
  std::uint64_t frames_emitted = 0;
  std::uint32_t target_global_id = 0;
  bool target_present = false;
  bool discontinuity_pending = true;
  std::uint64_t sequence = 0;
  std::uint64_t sample_cursor = 0;
  std::deque<PendingFrame> queue;
  std::vector<std::uint8_t> accum;
  std::uint64_t dropped_frames = 0;

  // --- Loop-thread-only state ---
  std::uint64_t last_ticks = 0;
  bool have_ticks = false;

  PipeWireBackendConfig config;

  // Called on the loop thread with the thread-loop lock held.
  void on_device_lost() {
    {
      std::lock_guard<std::mutex> guard(mu);
      if (state == DeviceState::Capturing || state == DeviceState::Opening) {
        state = DeviceState::Recovering;
      }
      discontinuity_pending = true;
      // Old-generation frames must never be delivered (TEST-AUD-005).
      queue.clear();
      accum.clear();
      dropped_frames = 0;
      ++reconnect_count;
    }
    have_ticks = false;
  }

  void on_streaming() {
    {
      std::lock_guard<std::mutex> guard(mu);
      ++generation;
      state = DeviceState::Capturing;
      discontinuity_pending = true;
    }
    have_ticks = false;
  }

  // Re-run pw_stream_connect with full format params. Called on the loop thread
  // with the thread-loop lock held when the target node reappears after a loss:
  // AUTOCONNECT alone cannot re-resolve a port name (e.g. *.monitor) to a
  // freshly recreated node.
  void reconnect_stream() {
    if (!stream) return;
    pw_stream_disconnect(stream);
    std::uint8_t buffer[512];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    struct spa_audio_info_raw info = SPA_AUDIO_INFO_RAW_INIT(
        .format = SPA_AUDIO_FORMAT_S16_LE,
        .flags = SPA_AUDIO_FLAG_NONE,
        .rate = config.sample_rate,
        .channels = config.channels);
    const spa_pod* params[1] = {
        spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
    pw_stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                      static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT |
                                                   PW_STREAM_FLAG_MAP_BUFFERS),
                      params, 1);
  }

  void push_pcm(const void* data, std::size_t bytes, std::uint64_t ts_ns) {
    const auto* src = static_cast<const std::uint8_t*>(data);
    accum.insert(accum.end(), src, src + bytes);
    std::lock_guard<std::mutex> guard(mu);
    while (accum.size() >= kFramePayloadBytes) {
      PendingFrame frame;
      frame.len = kFramePayloadBytes;
      frame.ts_ns = ts_ns;
      frame.discontinuity = discontinuity_pending;
      discontinuity_pending = false;
      std::memcpy(frame.bytes.data(), accum.data(), kFramePayloadBytes);
      accum.erase(accum.begin(), accum.begin() + kFramePayloadBytes);

      if (queue.size() >= config.max_buffered_frames) {
        queue.pop_front();
        ++dropped_frames;
        discontinuity_pending = true;
      }
      queue.push_back(std::move(frame));
    }
  }
};

namespace {

void on_registry_global(void* data, std::uint32_t id, std::uint32_t /*permissions*/,
                        const char* type, std::uint32_t /*version*/,
                        const struct spa_dict* props) {
  auto* impl = static_cast<PipeWireDeviceBackend::Impl*>(data);
  if (spa_streq(type, PW_TYPE_INTERFACE_Node)) {
    const char* name = dict_get(props, PW_KEY_NODE_NAME);
    // A null-sink's `.monitor` is a port on the sink Node, not its own global;
    // so a target like `diis-aud004-vsink.monitor` must also match the base
    // node name `diis-aud004-vsink` for hotplug tracking.
    const bool direct = name && impl->config.target_node_name == name;
    const bool monitor =
        name && impl->config.target_node_name == std::string(name) + ".monitor";
    if (direct || monitor) {
      bool need_reconnect = false;
      {
        std::lock_guard<std::mutex> guard(impl->mu);
        need_reconnect = !impl->target_present &&
                         impl->state == DeviceState::Recovering &&
                         impl->reconnect_count > 0;
        impl->target_global_id = id;
        impl->target_present = true;
      }
      if (need_reconnect) impl->reconnect_stream();
    }
  }
}

void on_registry_global_remove(void* data, std::uint32_t id) {
  auto* impl = static_cast<PipeWireDeviceBackend::Impl*>(data);
  bool lost = false;
  {
    std::lock_guard<std::mutex> guard(impl->mu);
    if (impl->target_global_id == id) {
      impl->target_global_id = 0;
      impl->target_present = false;
      lost = true;
    }
  }
  if (lost) impl->on_device_lost();
}

const pw_registry_events kRegistryEvents = {
    .version = PW_VERSION_REGISTRY_EVENTS,
    .global = on_registry_global,
    .global_remove = on_registry_global_remove,
};

void on_stream_state_changed(void* data, pw_stream_state /*old*/, pw_stream_state state,
                             const char* /*error*/) {
  auto* impl = static_cast<PipeWireDeviceBackend::Impl*>(data);
  if (state == PW_STREAM_STATE_STREAMING) {
    impl->on_streaming();
  } else if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
    bool was_capturing = false;
    {
      std::lock_guard<std::mutex> guard(impl->mu);
      was_capturing = impl->state == DeviceState::Capturing;
    }
    if (was_capturing) impl->on_device_lost();
  }
}

void on_stream_process(void* data) {
  auto* impl = static_cast<PipeWireDeviceBackend::Impl*>(data);
  pw_stream* stream = impl->stream;
  const std::uint64_t ts_ns = steady_clock_ns();

  std::size_t bytes_this_cycle = 0;
  pw_buffer* buf = nullptr;
  while ((buf = pw_stream_dequeue_buffer(stream)) != nullptr) {
    spa_buffer* spa = buf->buffer;
    if (spa && spa->n_datas > 0 && spa->datas[0].data &&
        spa->datas[0].chunk && spa->datas[0].chunk->size > 0) {
      const auto size = spa->datas[0].chunk->size;
      impl->push_pcm(spa->datas[0].data, size, ts_ns);
      bytes_this_cycle += size;
    }
    pw_stream_queue_buffer(stream, buf);
  }

  // Detect xrun / sample-clock gaps honestly from PipeWire's monotonic ticks.
  pw_time time{};
  if (pw_stream_get_time_n(stream, &time, sizeof(time)) == 0 &&
      time.rate.denom > 0 && time.rate.num > 0) {
    const std::uint64_t samples_seen = bytes_this_cycle / (kChannels * kBytesPerSample);
    if (impl->have_ticks) {
      // pw_time.ticks is in units of 1/rate.denom seconds; convert to samples.
      const std::uint64_t ticks_now = time.ticks * kSampleRate / time.rate.denom;
      const std::uint64_t delta = ticks_now > impl->last_ticks ? ticks_now - impl->last_ticks : 0;
      if (delta > samples_seen + kFrameSamples) {
        std::lock_guard<std::mutex> guard(impl->mu);
        ++impl->xrun_count;
        impl->discontinuity_pending = true;
      }
      impl->last_ticks = ticks_now;
    } else {
      impl->last_ticks = time.ticks * kSampleRate / time.rate.denom;
      impl->have_ticks = true;
    }
  }
}

const pw_stream_events kStreamEvents = {
    .version = PW_VERSION_STREAM_EVENTS,
    .destroy = nullptr,
    .state_changed = on_stream_state_changed,
    .control_info = nullptr,
    .io_changed = nullptr,
    .param_changed = nullptr,
    .add_buffer = nullptr,
    .remove_buffer = nullptr,
    .process = on_stream_process,
    .drained = nullptr,
    .command = nullptr,
    .trigger_done = nullptr,
};

}  // namespace

PipeWireDeviceBackend::PipeWireDeviceBackend(PipeWireBackendConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

PipeWireDeviceBackend::~PipeWireDeviceBackend() { close(); }

bool PipeWireDeviceBackend::open() {
  if (impl_->state != DeviceState::Closed) return false;
  init_pipewire_once();

  {
    std::lock_guard<std::mutex> guard(impl_->mu);
    impl_->state = DeviceState::Opening;
    impl_->accum.clear();
    impl_->queue.clear();
  }

  impl_->loop = pw_thread_loop_new("diis-capture", nullptr);
  if (!impl_->loop) return false;
  if (pw_thread_loop_start(impl_->loop) < 0) return false;

  pw_thread_loop_lock(impl_->loop);
  impl_->context = pw_context_new(pw_thread_loop_get_loop(impl_->loop), nullptr, 0);
  if (impl_->context) {
    impl_->core = pw_context_connect(impl_->context, nullptr, 0);
  }
  if (impl_->core) {
    impl_->registry = pw_core_get_registry(impl_->core, PW_VERSION_REGISTRY, 0);
    if (impl_->registry) {
      pw_registry_add_listener(impl_->registry, &impl_->registry_listener,
                               &kRegistryEvents, impl_.get());
    }

    pw_properties* props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture",
        PW_KEY_MEDIA_ROLE, "Communication", PW_KEY_TARGET_OBJECT,
        impl_->config.target_node_name.c_str(), nullptr);
    impl_->stream = pw_stream_new(impl_->core, "diis-audio-worker", props);
    if (impl_->stream) {
      pw_stream_add_listener(impl_->stream, &impl_->stream_listener,
                             &kStreamEvents, impl_.get());
      std::uint8_t buffer[512];
      spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
      struct spa_audio_info_raw info = SPA_AUDIO_INFO_RAW_INIT(
          .format = SPA_AUDIO_FORMAT_S16_LE,
          .flags = SPA_AUDIO_FLAG_NONE,
          .rate = impl_->config.sample_rate,
          .channels = impl_->config.channels);
      const spa_pod* params[1] = {
          spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
      pw_stream_connect(impl_->stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                        static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT |
                                                     PW_STREAM_FLAG_MAP_BUFFERS),
                        params, 1);
    }
  }
  pw_thread_loop_unlock(impl_->loop);

  bool ok = impl_->stream != nullptr;
  if (!ok) close();
  return ok;
}

void PipeWireDeviceBackend::close() {
  if (impl_->loop) {
    pw_thread_loop_lock(impl_->loop);
    if (impl_->stream) {
      spa_hook_remove(&impl_->stream_listener);
      pw_stream_disconnect(impl_->stream);
      pw_stream_destroy(impl_->stream);
      impl_->stream = nullptr;
    }
    if (impl_->registry) {
      spa_hook_remove(&impl_->registry_listener);
      pw_proxy_destroy(reinterpret_cast<pw_proxy*>(impl_->registry));
      impl_->registry = nullptr;
    }
    if (impl_->core) {
      pw_core_disconnect(impl_->core);
      impl_->core = nullptr;
    }
    if (impl_->context) {
      pw_context_destroy(impl_->context);
      impl_->context = nullptr;
    }
    pw_thread_loop_unlock(impl_->loop);
    pw_thread_loop_stop(impl_->loop);
    pw_thread_loop_destroy(impl_->loop);
    impl_->loop = nullptr;
  }
  std::lock_guard<std::mutex> guard(impl_->mu);
  impl_->state = DeviceState::Closed;
  impl_->target_global_id = 0;
  impl_->target_present = false;
  impl_->queue.clear();
  impl_->accum.clear();
}

DeviceState PipeWireDeviceBackend::state() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->state;
}

bool PipeWireDeviceBackend::read_frame(FrameHeader& header, void* payload, std::size_t cap,
                                       std::size_t& len) {
  Impl::PendingFrame frame;
  {
    std::lock_guard<std::mutex> guard(impl_->mu);
    if (impl_->state != DeviceState::Capturing || impl_->queue.empty()) return false;
    if (kFramePayloadBytes > cap) return false;
    frame = std::move(impl_->queue.front());
    impl_->queue.pop_front();

    header = FrameHeader{};
    header.generation = impl_->generation;
    header.sequence = impl_->sequence++;
    header.start_sample = impl_->sample_cursor;
    header.end_sample = impl_->sample_cursor + kFrameSamples;
    header.monotonic_timestamp_ns = frame.ts_ns;
    header.sample_rate = static_cast<std::uint32_t>(impl_->config.sample_rate);
    header.channels = impl_->config.channels;
    header.format = AudioFormat::S16LE;
    header.discontinuity = frame.discontinuity || impl_->discontinuity_pending;
    header.payload_bytes = static_cast<std::uint32_t>(frame.len);
    impl_->discontinuity_pending = false;
    impl_->sample_cursor += kFrameSamples;
    ++impl_->frames_emitted;
  }
  std::memcpy(payload, frame.bytes.data(), frame.len);
  len = frame.len;
  return true;
}

std::uint64_t PipeWireDeviceBackend::generation() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->generation;
}
std::uint64_t PipeWireDeviceBackend::xrun_count() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->xrun_count;
}
std::uint64_t PipeWireDeviceBackend::reconnect_count() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->reconnect_count;
}
std::uint64_t PipeWireDeviceBackend::frames_emitted() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->frames_emitted;
}
const std::string& PipeWireDeviceBackend::target_node_name() const {
  return impl_->config.target_node_name;
}

}  // namespace diis::audio
