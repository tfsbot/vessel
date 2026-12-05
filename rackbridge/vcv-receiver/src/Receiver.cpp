#include "plugin.hpp"
#include "RackBridgeCore.hpp"
#include "RackBridgeSocket.hpp"

#include <atomic>
#include <thread>

using namespace rackbridge;

static const int PPQN_CHOICES[] = {1, 2, 4, 8, 12, 16, 24, 48, 96};

// Single-producer / single-consumer queue of raw UDP payloads (network thread -> audio thread).
struct PacketQueue {
	static constexpr int N = 256;
	struct Slot { int len; uint8_t data[MAX_PACKET_BYTES]; };
	Slot slots[N];
	std::atomic<uint32_t> wr{0}, rd{0};

	bool push(const uint8_t* d, int len) {
		const uint32_t w = wr.load(std::memory_order_relaxed);
		if (w - rd.load(std::memory_order_acquire) >= (uint32_t)N) return false;
		Slot& s = slots[w % N];
		s.len = std::min<int>(len, (int)MAX_PACKET_BYTES);
		std::memcpy(s.data, d, s.len);
		wr.store(w + 1, std::memory_order_release);
		return true;
	}
	Slot* peek() {
		const uint32_t r = rd.load(std::memory_order_relaxed);
		if (r == wr.load(std::memory_order_acquire)) return nullptr;
		return &slots[r % N];
	}
	void pop() { rd.store(rd.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
};

struct Receiver : Module {
	enum ParamId { STREAM_PARAM, CHANNEL_PARAM, POLY_PARAM, PPQN_PARAM, DELAY_PARAM, PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId {
		VOCT_OUTPUT, GATE_OUTPUT, VEL_OUTPUT,
		RETRIG_OUTPUT, PW_OUTPUT, MW_OUTPUT,
		AT_OUTPUT, BPM_OUTPUT, RUN_OUTPUT,
		CLOCK_OUTPUT, BAR_OUTPUT, RESET_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { LINK_LIGHT, ERROR_LIGHT, MIDI_LIGHT, LIGHTS_LEN };

	Core core;
	PacketQueue queue;
	std::thread netThread;
	std::atomic<bool> running{true};
	std::atomic<int> desiredStream{1};
	std::atomic<bool> bindFailed{false};
	dsp::ClockDivider paramDivider, lightDivider;
	float midiLightTimer = 0.f;

	Receiver() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(STREAM_PARAM, 1.f, 16.f, 1.f, "Stream (match the plugin; UDP port 47000 + stream - 1)")->snapEnabled = true;
		configParam(CHANNEL_PARAM, 0.f, 16.f, 0.f, "MIDI channel (0 = omni)")->snapEnabled = true;
		configParam(POLY_PARAM, 1.f, 16.f, 8.f, "Polyphony channels")->snapEnabled = true;
		configSwitch(PPQN_PARAM, 0.f, 8.f, 6.f, "Clock resolution",
			{"1 PPQN (quarter)", "2 PPQN (8th)", "4 PPQN (16th)", "8 PPQN (32nd)", "12 PPQN (16th triplet x2)",
			 "16 PPQN", "24 PPQN (MIDI clock)", "48 PPQN", "96 PPQN"});
		configParam(DELAY_PARAM, 0.f, 30.f, 0.f, "Jitter buffer", " ms");
		configOutput(VOCT_OUTPUT, "1V/octave pitch");
		configOutput(GATE_OUTPUT, "Gate");
		configOutput(VEL_OUTPUT, "Velocity");
		configOutput(RETRIG_OUTPUT, "Retrigger");
		configOutput(PW_OUTPUT, "Pitch wheel (±5V)");
		configOutput(MW_OUTPUT, "Mod wheel");
		configOutput(AT_OUTPUT, "Channel aftertouch");
		configOutput(BPM_OUTPUT, "Tempo (VCV BPM standard: 0V = 120 BPM, +1V per doubling)");
		configOutput(RUN_OUTPUT, "Run (high while Ableton is playing)");
		configOutput(CLOCK_OUTPUT, "Clock");
		configOutput(BAR_OUTPUT, "Bar (pulse on every downbeat)");
		configOutput(RESET_OUTPUT, "Reset (on play, loop and relocate)");
		configLight(LINK_LIGHT, "Receiving from Ableton");
		configLight(ERROR_LIGHT, "Port in use (another Receiver on this stream?)");
		configLight(MIDI_LIGHT, "MIDI activity");

		paramDivider.setDivision(64);
		lightDivider.setDivision(256);
		core.setSampleRate(APP->engine->getSampleRate());
		readParams();
		netThread = std::thread([this] { networkLoop(); });
	}

	~Receiver() override {
		running = false;
		if (netThread.joinable()) netThread.join();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		core.setSampleRate(e.sampleRate);
	}

	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		core.panic();
	}

	void readParams() {
		desiredStream = (int)params[STREAM_PARAM].getValue();
		core.midiChannel = (int)params[CHANNEL_PARAM].getValue();
		core.polyChannels = (int)params[POLY_PARAM].getValue();
		core.ppqn = PPQN_CHOICES[clamp((int)params[PPQN_PARAM].getValue(), 0, 8)];
		core.delaySec = params[DELAY_PARAM].getValue() / 1000.0;
	}

	void process(const ProcessArgs& args) override {
		if (paramDivider.process()) readParams();

		while (PacketQueue::Slot* s = queue.peek()) {
			core.onPacket(s->data, s->len);
			queue.pop();
		}
		core.step();

		const int poly = core.polyChannels;
		outputs[VOCT_OUTPUT].setChannels(poly);
		outputs[GATE_OUTPUT].setChannels(poly);
		outputs[VEL_OUTPUT].setChannels(poly);
		outputs[RETRIG_OUTPUT].setChannels(poly);
		for (int c = 0; c < poly; ++c) {
			outputs[VOCT_OUTPUT].setVoltage(core.voct[c], c);
			outputs[GATE_OUTPUT].setVoltage(core.gate[c], c);
			outputs[VEL_OUTPUT].setVoltage(core.vel[c], c);
			outputs[RETRIG_OUTPUT].setVoltage(core.retrig[c], c);
		}
		outputs[PW_OUTPUT].setVoltage(core.pitchBend);
		outputs[MW_OUTPUT].setVoltage(core.modWheel);
		outputs[AT_OUTPUT].setVoltage(core.aftertouch);
		outputs[BPM_OUTPUT].setVoltage(core.bpmCv);
		outputs[RUN_OUTPUT].setVoltage(core.run);
		outputs[CLOCK_OUTPUT].setVoltage(core.clock);
		outputs[BAR_OUTPUT].setVoltage(core.bar);
		outputs[RESET_OUTPUT].setVoltage(core.reset);

		if (core.midiActivity) { midiLightTimer = 0.05f; core.midiActivity = false; }
		midiLightTimer -= args.sampleTime;
		if (lightDivider.process()) {
			lights[LINK_LIGHT].setBrightness(core.linked ? 1.f : 0.f);
			lights[ERROR_LIGHT].setBrightness(bindFailed ? 1.f : 0.f);
			lights[MIDI_LIGHT].setBrightness(midiLightTimer > 0 ? 1.f : 0.f);
		}
	}

	// Network thread: owns the socket, answers discovery queries, queues data packets.
	void networkLoop() {
		UdpSocket sock;
		int boundStream = 0;
		char hostname[32] = "vcv-rack";
#ifndef _WIN32
		gethostname(hostname, sizeof hostname - 1);
		hostname[sizeof hostname - 1] = 0;
#endif
		uint8_t buf[MAX_PACKET_BYTES + 64];
		double lastBindAttempt = -10;

		while (running) {
			const int want = desiredStream.load();
			if (want != boundStream) {
				const double now = system::getTime();
				if (now - lastBindAttempt < 1.0 && boundStream == -1 && want == lastWanted) {
					system::sleep(0.05);
					continue;
				}
				lastBindAttempt = now;
				lastWanted = want;
				sock.open();
				if (sock.bind(uint16_t(BASE_PORT + want - 1))) {
					sock.setRecvTimeoutMs(50);
					boundStream = want;
					bindFailed = false;
				}
				else {
					sock.close();
					boundStream = -1;
					bindFailed = true;
					continue;
				}
			}

			Endpoint from;
			const int len = sock.recvFrom(buf, sizeof buf, from);
			if (len <= 0 || !validHeader(buf, (size_t)len, (uint8_t)boundStream)) continue;

			PacketHeader h;
			std::memcpy(&h, buf, sizeof h);
			if (h.type == PKT_DATA) {
				queue.push(buf, len);
			}
			else if (h.type == PKT_QUERY) {
				HelloPacket hello{};
				initHeader(hello.hdr, PKT_HELLO, (uint8_t)boundStream, h.session, 0);
				std::snprintf(hello.name, sizeof hello.name, "%s", hostname);
				sock.sendTo(&hello, sizeof hello, from);
			}
		}
		sock.close();
	}
	int lastWanted = 0;
};

struct ReceiverWidget : ModuleWidget {
	ReceiverWidget(Receiver* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Receiver.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		addChild(new PanelLabel(Vec(30.48, 9.5), "RACKBRIDGE", 10.f));

		const float cx[3] = {11.5f, 30.48f, 49.46f};

		// Knobs
		auto knob = [&](int id, float x, float y, const char* label) {
			addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(x, y)), module, id));
			addChild(new PanelLabel(Vec(x, y - 7.8f), label));
		};
		knob(Receiver::STREAM_PARAM, cx[0], 26.f, "STREAM");
		knob(Receiver::CHANNEL_PARAM, cx[1], 26.f, "CHAN");
		knob(Receiver::POLY_PARAM, cx[2], 26.f, "POLY");
		knob(Receiver::PPQN_PARAM, cx[0], 43.f, "PPQN");
		knob(Receiver::DELAY_PARAM, cx[1], 43.f, "DELAY");

		// Lights
		addChild(createLightCentered<MediumLight<GreenLight>>(mm2px(Vec(cx[2] - 5.f, 40.f)), module, Receiver::LINK_LIGHT));
		addChild(createLightCentered<MediumLight<YellowLight>>(mm2px(Vec(cx[2], 40.f)), module, Receiver::MIDI_LIGHT));
		addChild(createLightCentered<MediumLight<RedLight>>(mm2px(Vec(cx[2] + 5.f, 40.f)), module, Receiver::ERROR_LIGHT));
		addChild(new PanelLabel(Vec(cx[2], 45.5f), "LNK MIDI ERR", 5.5f));

		// Outputs
		struct { int id; const char* label; } outs[12] = {
			{Receiver::VOCT_OUTPUT, "V/OCT"}, {Receiver::GATE_OUTPUT, "GATE"}, {Receiver::VEL_OUTPUT, "VEL"},
			{Receiver::RETRIG_OUTPUT, "RTRG"}, {Receiver::PW_OUTPUT, "PW"}, {Receiver::MW_OUTPUT, "MW"},
			{Receiver::AT_OUTPUT, "AFT"}, {Receiver::BPM_OUTPUT, "BPM"}, {Receiver::RUN_OUTPUT, "RUN"},
			{Receiver::CLOCK_OUTPUT, "CLK"}, {Receiver::BAR_OUTPUT, "BAR"}, {Receiver::RESET_OUTPUT, "RST"},
		};
		const float rowY[4] = {63.f, 79.f, 95.f, 113.f};
		for (int i = 0; i < 12; ++i) {
			const float x = cx[i % 3], y = rowY[i / 3];
			addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, y)), module, outs[i].id));
			addChild(new PanelLabel(Vec(x, y - 6.8f), outs[i].label));
		}
	}
};

Model* modelReceiver = createModel<Receiver, ReceiverWidget>("Receiver");
