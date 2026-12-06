#include "runner.h"

#include "cores.h"

#include <algorithm>
#include <alsa/asoundlib.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <pthread.h>

namespace vemu {

class Runner::Midi {
public:
    uint64_t messages = 0, sysex = 0;

    // opens the port; a second unit on the same PC gets " 2" appended to its name, and so on
    bool open(const std::string &wanted, std::string &name)
    {
        if (snd_seq_open(&seq_, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return false;
        snd_seq_set_client_name(seq_, "Vemu");
        snd_seq_set_input_buffer_size(seq_, 1 << 17);
        name = wanted;
        for (int n = 2; taken(name) && n < 100; n++) name = wanted + " " + std::to_string(n);
        port_ = snd_seq_create_simple_port(seq_, name.c_str(),
            SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE,
            SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
        return port_ >= 0;
    }
    ~Midi() { if (seq_) snd_seq_close(seq_); }

    int subscribers()
    {
        snd_seq_port_info_t *info;
        snd_seq_port_info_alloca(&info);
        return snd_seq_get_port_info(seq_, port_, info) < 0 ? 0 : snd_seq_port_info_get_read_use(info);
    }

    // returns the number of messages handed to the unit
    unsigned receive(Unit &machine)
    {
        unsigned count = 0;
        snd_seq_event_t *ev;
        while (snd_seq_event_input_pending(seq_, 1) > 0 && snd_seq_event_input(seq_, &ev) >= 0) {
            auto channel = [&](int status, int ch, int d1, int d2) {
                std::vector<uint8_t> m{ (uint8_t)(status | (ch & 15)), (uint8_t)(d1 & 127) };
                if (d2 >= 0) m.push_back((uint8_t)(d2 & 127));
                if (trace_) print("in", m);
                machine.midi(m);
                messages++;
                count++;
            };
            const auto &n = ev->data.note;
            const auto &c = ev->data.control;
            switch (ev->type) {
            case SND_SEQ_EVENT_NOTEON:     channel(0x90, n.channel, n.note, n.velocity); break;
            case SND_SEQ_EVENT_NOTEOFF:    channel(0x80, n.channel, n.note, n.velocity); break;
            case SND_SEQ_EVENT_KEYPRESS:   channel(0xA0, n.channel, n.note, n.velocity); break;
            case SND_SEQ_EVENT_CONTROLLER: channel(0xB0, c.channel, (int)c.param, c.value); break;
            case SND_SEQ_EVENT_PGMCHANGE:  channel(0xC0, c.channel, c.value, -1); break;
            case SND_SEQ_EVENT_CHANPRESS:  channel(0xD0, c.channel, c.value, -1); break;
            case SND_SEQ_EVENT_PITCHBEND:  channel(0xE0, c.channel, (c.value + 8192) & 127, (c.value + 8192) >> 7); break;
            case SND_SEQ_EVENT_SYSEX: {                 // may arrive in pieces
                const uint8_t *d = (const uint8_t *)ev->data.ext.ptr;
                for (unsigned i = 0; i < ev->data.ext.len; i++) {
                    if (d[i] == 0xF0) buffer_.clear();
                    if (d[i] == 0xF0 || !buffer_.empty()) buffer_.push_back(d[i]);
                    if (d[i] == 0xF7 && !buffer_.empty()) {
                        if (trace_) print("in", buffer_);
                        machine.midi(buffer_);
                        sysex++;
                        count++;
                        buffer_.clear();
                    }
                    if (buffer_.size() > 0x8000) buffer_.clear();
                }
                break;
            }
            default: break;
            }
        }
        return count;
    }

    void pollFds(std::vector<pollfd> &fds)
    {
        const int n = snd_seq_poll_descriptors_count(seq_, POLLIN);
        const size_t at = fds.size();
        fds.resize(at + (size_t)n);
        snd_seq_poll_descriptors(seq_, &fds[at], (unsigned)n, POLLIN);
    }

    void send(const std::vector<uint8_t> &m)
    {
        if (trace_) print("out", m);
        snd_seq_event_t ev;
        snd_seq_ev_clear(&ev);
        snd_seq_ev_set_sysex(&ev, (unsigned)m.size(), (void *)m.data());
        snd_seq_ev_set_source(&ev, port_);
        snd_seq_ev_set_subs(&ev);
        snd_seq_ev_set_direct(&ev);
        snd_seq_event_output_direct(seq_, &ev);
    }

private:
    snd_seq_t *seq_ = nullptr;
    int port_ = -1;
    std::vector<uint8_t> buffer_;
    const bool trace_ = std::getenv("VEMU_TRACE") != nullptr;      // MIDI in and out on stderr

    static void print(const char *way, const std::vector<uint8_t> &m)
    {
        static const auto t0 = std::chrono::steady_clock::now();
        std::fprintf(stderr, "[%.2f] %s %zu:", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), way, m.size());
        for (size_t i = 0; i < m.size() && i < 40; i++) std::fprintf(stderr, " %02X", m[i]);
        std::fprintf(stderr, "\n");
    }

    bool taken(const std::string &name)
    {
        snd_seq_client_info_t *client;
        snd_seq_port_info_t *port;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&port);
        snd_seq_client_info_set_client(client, -1);
        while (snd_seq_query_next_client(seq_, client) >= 0) {
            snd_seq_port_info_set_client(port, snd_seq_client_info_get_client(client));
            snd_seq_port_info_set_port(port, -1);
            while (snd_seq_query_next_port(seq_, port) >= 0)
                if (name == snd_seq_port_info_get_name(port)) return true;
        }
        return false;
    }
};

Runner::Runner() = default;
Runner::~Runner() { stop(); }

bool Runner::start(const Config &config, const LiveOptions &o, std::string &error)
{
    stop();
    unit_ = std::make_unique<Unit>();
    Config live = config;
    live.effectsThread = std::thread::hardware_concurrency() > 1;
    unit_->midiOut = [this](const std::vector<uint8_t> &m, int cable) { if (cable == 0 && midi_) midi_->send(m); };
    if (!unit_->start(live, error)) return false;
    wantedPort_ = o.port;
    if (o.audio != "none") {
        snd_pcm_t *pcm = nullptr;
        int err = snd_pcm_open(&pcm, o.audio.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
        if (err >= 0)
            err = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S32_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, SAMPLE_RATE, 1,
                                     (unsigned)(o.latencyFrames * 1000000ull / SAMPLE_RATE));
        if (err < 0) {
            error = "audio device " + o.audio + ": " + snd_strerror(err);
            if (pcm) snd_pcm_close(pcm);
            return false;
        }
        pcm_ = pcm;
    }
    volume_ = o.volume;
    snapshot_ = Snapshot{};
    snapshot_.lcd = unit_->lcd();
    snapshot_.program = unit_->program();
    snapshot_.running = true;
    panel_.clear();
    typed_.clear();
    stop_ = false;
    thread_ = std::thread([this] { run(); });
    sched_param priority{};
    priority.sched_priority = 20;                   // refused without the right to: then at normal priority
    pthread_setschedparam(thread_.native_handle(), SCHED_RR, &priority);
    return true;
}

void Runner::stop()
{
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    if (pcm_) snd_pcm_close((snd_pcm_t *)pcm_);
    pcm_ = nullptr;
    closePort();
    unit_.reset();
    std::lock_guard<std::mutex> lock(mutex_);
    snapshot_.running = false;
    snapshot_.port.clear();
}

void Runner::closePort()
{
    if (!midi_) return;
    midi_.reset();
    portName_.clear();
    closed_ = std::chrono::steady_clock::now();
}

void Runner::panel(uint32_t raw)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (panel_.size() < 512) panel_.push_back(raw);
}

void Runner::midi(const std::vector<uint8_t> &message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (typed_.size() < 512) typed_.push_back(message);
}

Snapshot Runner::snapshot()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

void Runner::run()
{
    useFastCores();
    snd_pcm_t *pcm = (snd_pcm_t *)pcm_;
    uint64_t blocks = 0, underruns = 0, slow = 0, messages = 0, sysex = 0, since = 0;
    unsigned started = 0;
    int subscribers = 0;
    bool portFailed = false;
    auto paced = std::chrono::steady_clock::now();
    Unit &u = *unit_;
    while (!stop_) {
        if (u.starts() != started) {            // a new program: the old USB device is gone
            started = u.starts();
            since = blocks;
            closePort();
        }
        if (!u.usb()) closePort();
        else if (!midi_ && !portFailed &&
                 std::chrono::steady_clock::now() - closed_ >= std::chrono::milliseconds(1500)) {
            midi_ = std::make_unique<Midi>();
            if (!midi_->open(wantedPort_, portName_)) {
                std::fprintf(stderr, "vemu: cannot open the ALSA sequencer\n");
                midi_.reset();
                portFailed = true;
            }
            subscribers = 0;
            u.usbHost(false);                   // no host until an ALSA client subscribes
        }
        // Wait until the card has room for the next block (without sound: until it is due). A message that comes in
        // meanwhile is answered at once, between blocks: the PC program sends one request, waits for the answer,
        // and a patch load is a thousand of those.
        std::vector<pollfd> fds;
        auto serve = [&](long nanoseconds) {
            fds.clear();
            if (pcm) {
                const int n = snd_pcm_poll_descriptors_count(pcm);
                if (n > 0) { fds.resize((size_t)n); snd_pcm_poll_descriptors(pcm, fds.data(), (unsigned)n); }
            }
            if (midi_) midi_->pollFds(fds);
            timespec limit{ nanoseconds / 1000000000L, nanoseconds % 1000000000L };
            ppoll(fds.data(), fds.size(), &limit, nullptr);
            if (midi_ && midi_->receive(u)) u.midiNow();
        };
        if (pcm) {
            while (!stop_) {
                const snd_pcm_sframes_t room = snd_pcm_avail_update(pcm);
                if (room < 0 || room >= (snd_pcm_sframes_t)BLOCK_FRAMES) break;     // an error: the write recovers
                serve(20000000);
            }
        } else {
            paced += std::chrono::nanoseconds(1000000000ull * BLOCK_FRAMES / SAMPLE_RATE);
            for (;;) {
                const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(paced - std::chrono::steady_clock::now());
                if (stop_ || left.count() <= 0) break;
                serve(std::min<long>((long)left.count(), 20000000));
            }
        }
        if (midi_) midi_->receive(u);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (uint32_t p : panel_) u.panel(p);
            panel_.clear();
            for (const auto &message : typed_) u.midi(message);
            typed_.clear();
        }
        int32_t out[BLOCK_FRAMES * 2];
        const auto before = std::chrono::steady_clock::now();
        u.block(out);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
        if (took > (double)BLOCK_FRAMES / SAMPLE_RATE && blocks - since > SAMPLE_RATE / BLOCK_FRAMES) slow++;
        const double volume = volume_;
        if (volume != 1.0)
            for (int32_t &v : out) v = (int32_t)std::max(-2147483648.0, std::min(2147483647.0, v * volume));
        if (pcm) {
            const int32_t *p = out;
            snd_pcm_uframes_t left = BLOCK_FRAMES;
            while (left && !stop_) {
                snd_pcm_sframes_t n = snd_pcm_writei(pcm, p, left);
                if (n < 0) {
                    underruns++;
                    if (snd_pcm_recover(pcm, (int)n, 1) < 0) { pcm = nullptr; break; }      // device gone: go on silent
                    continue;
                }
                p += 2 * n;
                left -= (snd_pcm_uframes_t)n;
            }
        }
        if (++blocks - since == SAMPLE_RATE / BLOCK_FRAMES) u.resetLoad();    // start-up is not part of the load
        if (midi_ && blocks % 256 == 1) { subscribers = midi_->subscribers(); u.usbHost(subscribers > 0); }
        const std::string failure = u.failure();
        if (blocks % 16 == 0 || !failure.empty()) {
            if (midi_) { messages = midi_->messages; sysex = midi_->sysex; }
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.lcd = u.lcd();
            snapshot_.load = u.load();
            snapshot_.program = u.program();
            snapshot_.ledsDriven = u.panelLeds(snapshot_.leds);
            snapshot_.port = portName_;
            snapshot_.blocks = blocks;
            snapshot_.underruns = underruns;
            snapshot_.slow = slow;
            snapshot_.midiIn = messages;
            snapshot_.sysexIn = sysex;
            snapshot_.subscribers = midi_ ? subscribers : 0;
            snapshot_.failure = failure;
            snapshot_.running = failure.empty();
        }
        if (!failure.empty()) break;
    }
}

} // namespace vemu
