// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "plugin.hpp"
#include "AdatLayout.hpp"
#include "AdatModule.hpp"
#include "AdatScreen.hpp"
#include "Jack.hpp"

using adat::CHANNELS;

namespace {

Vec at(adatlayout::Point p) { return Vec(p.x, p.y); }

////////////////////
// Lights
////////////////////

struct SignalLight : app::ModuleLightWidget {
	SignalLight() {
		box.size = Vec(adatlayout::LIGHT_SIZE, adatlayout::LIGHT_SIZE);
		bgColor = nvgRGB(0x15, 0x12, 0x0f);
		addBaseColor(nvgRGB(0xff, 0x40, 0x38));
		addBaseColor(nvgRGB(0x4a, 0x7d, 0xff));
	}
};

struct ClipLight : app::ModuleLightWidget {
	ClipLight() {
		box.size = Vec(adatlayout::CLIP_WIDTH, adatlayout::CLIP_HEIGHT);
		bgColor = nvgRGB(0x15, 0x12, 0x0f);
		addBaseColor(nvgRGB(0xff, 0xc5, 0x31));
	}
	void bar(NVGcontext* vg, NVGcolor c) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 1.2f);
		nvgFillColor(vg, c);
		nvgFill(vg);
	}
	void drawBackground(const DrawArgs& args) override { bar(args.vg, bgColor); }
	void drawLight(const DrawArgs& args) override { if (color.a > 0.f) bar(args.vg, color); }
};

/** Fades the channels that the open device doesn't have. */
struct InactiveShade : widget::TransparentWidget {
	AdatModule* module = nullptr;

	void draw(const DrawArgs& args) override {
		if (!module || !module->port.getDevice()) return;
		for (int i = 0; i < CHANNELS; i++) {
			if (i >= module->port.activeOut) shade(args.vg, adatlayout::toJack(i), nvgRGBA(0x23, 0x20, 0x1e, 0xb0));
			if (i >= module->port.activeIn) shade(args.vg, adatlayout::fromJack(i), nvgRGBA(0x40, 0x3c, 0x38, 0xb0));
		}
	}
	void shade(NVGcontext* vg, adatlayout::Point p, NVGcolor color) {
		nvgBeginPath(vg);
		nvgRect(vg, p.x - 18, p.y - 24, 36, 37);
		nvgFillColor(vg, color);
		nvgFill(vg);
	}
};

////////////////////
// Menus
////////////////////

/** A menu may outlive its module, so each action looks the module up again. */
AdatModule* findModule(int64_t id) {
	return dynamic_cast<AdatModule*>(APP->engine->getModule(id));
}

void addDriverItems(ui::Menu* menu, AdatModule* module) {
	int64_t id = module->id;
	menu->addChild(createMenuLabel("Audio driver"));
	for (int driverId : audio::getDriverIds())
		menu->addChild(createCheckMenuItem(audio::getDriver(driverId)->getName(), "",
			[=]() { AdatModule* m = findModule(id); return m && m->port.getDriverId() == driverId; },
			[=]() { if (AdatModule* m = findModule(id)) m->port.selectDriver(driverId); }));
}

/** Rack's own device menu lists every device once per 8 channels, and goes back
to one of those blocks. This one leaves the channels as they are. */
void addDeviceItems(ui::Menu* menu, AdatModule* module) {
	int64_t id = module->id;
	auto add = [&](const std::string& name, const std::string& channels, int deviceId) {
		menu->addChild(createCheckMenuItem(name, channels,
			[=]() { AdatModule* m = findModule(id); return m && m->port.getDeviceId() == deviceId; },
			[=]() { if (AdatModule* m = findModule(id)) m->port.setDeviceId(deviceId); }));
	};
	menu->addChild(createMenuLabel("Audio device"));
	add("(No device)", "", -1);
	for (int deviceId : module->port.getDeviceIds())
		add(module->port.getDeviceName(deviceId),
			string::f("%d in, %d out", module->port.getDeviceNumInputs(deviceId), module->port.getDeviceNumOutputs(deviceId)), deviceId);
}

void addStartItems(ui::Menu* menu, AdatModule* module, AdatModule::Direction direction) {
	int64_t id = module->id;
	audio::Device* device = module->port.getDevice();
	bool out = direction == AdatModule::TO;
	int channels = !device ? 32 : out ? device->getNumOutputs() : device->getNumInputs();
	menu->addChild(createMenuLabel(out ? "Send TO ES-10 on channels" : "Receive FROM ES-10 on channels"));
	for (int start = 0; start < std::min(channels, 128); start++)
		menu->addChild(createCheckMenuItem(adat::rangeText(start, device ? adat::activeChannels(channels, start) : CHANNELS), "",
			[=]() {
				AdatModule* m = findModule(id);
				return m && (out ? m->port.getStart().out : m->port.getStart().in) == start;
			},
			[=]() {
				AdatModule* m = findModule(id);
				if (!m) return;
				AdatPort::Start both = m->port.getStart();
				(out ? both.out : both.in) = start;
				m->port.setStart(both);
			}));
}

/** The steps for calibrating one output with a multimeter. Closing it, however
that happens, puts the channel back to its input. */
struct OutputCalibrationMenu : ui::Menu {
	int64_t moduleId = -1;
	int channel = 0;
	bool sent[2] = {};
	ui::TextField* readings[2] = {};
	ui::MenuLabel* message = nullptr;

	struct Step : ui::MenuItem {
		std::function<void()> action;
		std::function<bool()> checked;
		void step() override {
			rightText = CHECKMARK(checked && checked());
			MenuItem::step();
		}
		void onAction(const ActionEvent& e) override {
			action();
			e.unconsume(); // stay open
		}
	};

	~OutputCalibrationMenu() {
		if (AdatModule* m = findModule(moduleId)) m->stopRaw();
	}

	Step* addStep(const std::string& text) {
		auto* item = createMenuItem<Step>(text);
		addChild(item);
		return item;
	}

	void build(AdatModule* module, int channel) {
		moduleId = module->id;
		this->channel = channel;
		addChild(createMenuLabel(string::f("Calibrate TO ES-10 %d", channel + 1)));
		addChild(createMenuLabel(string::f("Put the meter on the ES-10's output jack %d", channel + 1)));
		for (int i = 0; i < 2; i++) {
			float volts = i ? adat::HIGH_VOLTS : adat::LOW_VOLTS;
			Step* send = addStep(string::f("%d. Send raw %g V", i + 1, volts));
			send->action = [=]() {
				AdatModule* m = findModule(moduleId);
				if (!m) return;
				m->sendRaw(this->channel, volts);
				sent[i] = true;
				APP->event->setSelectedWidget(readings[i]);
			};
			send->checked = [=]() {
				AdatModule* m = findModule(moduleId);
				return m && m->isSendingRaw(this->channel, volts);
			};
			readings[i] = new ui::TextField;
			readings[i]->box.size.x = 220;
			readings[i]->placeholder = string::f("Meter reading at %g V", volts);
			addChild(readings[i]);
		}
		readings[0]->nextField = readings[0]->prevField = readings[1];
		readings[1]->nextField = readings[1]->prevField = readings[0];
		addStep("3. Save calibration")->action = [=]() { save(); };
		message = createMenuLabel("");
		addChild(message);
	}

	void save() {
		AdatModule* m = findModule(moduleId);
		if (!m) return;
		float low, high;
		if (!sent[0] || !sent[1])
			message->text = "Do steps 1 and 2 first";
		else if (!adat::parseVolts(readings[0]->text, low) || !adat::parseVolts(readings[1]->text, high))
			message->text = "Type both readings, such as 5.483";
		else {
			adat::Calibration c;
			adat::Fit fit = adat::fitOutput(low, high, c);
			if (fit == adat::Fit::OK) {
				m->setCalibration(AdatModule::TO, channel, c);
				message->text = string::f("Saved: gain %.4f, offset %.1f mV", c.gain, c.offset * 1000);
			}
			else
				message->text = std::string("Not saved. ") + adat::describe(fit);
		}
	}
};

/** Opens a menu on a click. */
struct ClickArea : widget::OpaqueWidget {
	std::function<void(ui::Menu*)> fill;
	void onButton(const ButtonEvent& e) override {
		if (fill && e.action == GLFW_PRESS && (e.button == GLFW_MOUSE_BUTTON_LEFT)) {
			fill(createMenu());
			e.consume(this);
		}
	}
};

/** One of Rack's audio choices, for its menu only. AdatScreen draws the text. */
template <class TChoice>
struct HiddenChoice : TChoice {
	void step() override { widget::OpaqueWidget::step(); }
	void draw(const widget::Widget::DrawArgs& args) override {}
	void drawLayer(const widget::Widget::DrawArgs& args, int layer) override {}
};

////////////////////
// The panel
////////////////////

struct ScreenWidget : widget::TransparentWidget {
	AdatScreen screen;
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::plugin(pluginInstance, "res/fonts/Manrope-Medium.ttf"));
		if (font && font->handle >= 0) screen.draw(args.vg, font->handle);
	}
};

struct AdatCv8Widget : app::ModuleWidget {
	static constexpr double MESSAGE_SECONDS = 10.0;
	ScreenWidget* display;
	std::string message;
	bool messageWarns = false;
	double messageTime = -1e9;

	AdatModule* adatModule() { return static_cast<AdatModule*>(module); }

	template <class T>
	T* addArea(adatlayout::Rect r) {
		T* area = createWidget<T>(Vec(r.x, r.y));
		area->box.size = Vec(r.w, r.h);
		addChild(area);
		return area;
	}

	AdatCv8Widget(AdatModule* module) {
		using namespace adatlayout;
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/AdatCv8.svg")));

		for (int i = 0; i < CHANNELS; i++) {
			Point to = toJack(i), from = fromJack(i);
			addInput(createInputCentered<TriggerJack>(at(to), module, AdatModule::TO_INPUT + i));
			addOutput(createOutputCentered<AudioJack>(at(from), module, AdatModule::FROM_OUTPUT + i));
			addChild(createLightCentered<SignalLight>(Vec(to.x + adatlayout::TO_LIGHT, to.y - LABEL_UP), module, AdatModule::TO_LIGHT + 2 * i));
			addChild(createLightCentered<SignalLight>(Vec(from.x + adatlayout::FROM_LIGHT, from.y - LABEL_UP), module, AdatModule::FROM_LIGHT + 2 * i));
			addChild(createLightCentered<ClipLight>(Vec(to.x + CLIP, to.y - LABEL_UP), module, AdatModule::CLIP_LIGHT + i));
		}
		auto* shade = addArea<InactiveShade>({0, 0, WIDTH, HEIGHT});
		shade->module = module;
		display = addArea<ScreenWidget>({0, 0, WIDTH, HEIGHT});
		updateScreen();
		if (!module) return;

		addArea<ClickArea>(DRIVER)->fill = [=](ui::Menu* menu) { addDriverItems(menu, module); };
		addArea<ClickArea>(DEVICE)->fill = [=](ui::Menu* menu) { addDeviceItems(menu, module); };
		addArea<HiddenChoice<app::AudioSampleRateChoice>>(RATE)->port = &module->port;
		addArea<HiddenChoice<app::AudioBlockSizeChoice>>(BLOCK)->port = &module->port;
		addArea<ClickArea>(OUT_RANGE)->fill = [=](ui::Menu* menu) { addStartItems(menu, module, AdatModule::TO); };
		addArea<ClickArea>(IN_RANGE)->fill = [=](ui::Menu* menu) { addStartItems(menu, module, AdatModule::FROM); };
	}

	void say(const std::string& text, bool warns) {
		message = text;
		messageWarns = warns;
		messageTime = system::getTime();
	}

	void updateScreen() {
		AdatScreen& s = display->screen;
		s = AdatScreen();
		AdatModule* m = adatModule();
		AdatPort* port = m ? &m->port : nullptr;
		audio::Device* device = port ? port->getDevice() : nullptr;
		AdatPort::Start start = port ? port->getStart() : AdatPort::Start(adat::DEFAULT_START, adat::DEFAULT_START);
		s.driver = port ? port->getDriverName() : "Core Audio";
		if (s.driver.empty()) s.driver = "(No driver)";
		s.device = device ? device->getName() : "(No device)";
		float rate = device ? port->getSampleRate() : 0.f;
		s.rate = rate > 0 ? string::f("%g kHz", rate / 1000) : "--- kHz";
		int block = device ? port->getBlockSize() : 0;
		s.block = block > 0 ? string::f("Block %d", block) : "Block ---";
		int out = device ? port->getNumOutputs() : CHANNELS, in = device ? port->getNumInputs() : CHANNELS;
		s.out = adat::rangeText(start.out, out);
		s.in = adat::rangeText(start.in, in);

		auto status = [&](const std::string& text, bool warning) {
			s.status = text;
			s.warning = warning;
		};
		float engineRate = m ? APP->engine->getSampleRate() : 0.f;
		if (m && m->rawSending() >= 0) status(string::f("Sending raw volts on TO %d", m->rawSending() + 1), true);
		else if (m && m->isTesting()) status("Testing, about 2 seconds…", false);
		else if (system::getTime() - messageTime < MESSAGE_SECONDS) status(message, messageWarns);
		else if (!device) status("Click above to choose a device", false);
		else if (port->hasOverlap()) status("Another module sends on these channels", true);
		else if (rate != engineRate) status(string::f("Resampling: Rack %g, device %g kHz", engineRate / 1000, rate / 1000), true);
		else if (out < CHANNELS || in < CHANNELS) status("Device has fewer channels here", true);
		else status("Rates match, no resampling", false);
	}

	void step() override {
		if (AdatModule* m = adatModule()) {
			AdatModule::Result r;
			if (m->takeResult(r)) {
				if (r.test == AdatModule::Test::CALIBRATE)
					say(string::f("FROM %d: %s", r.channel + 1, adat::describe(r.fit)), r.fit != adat::Fit::OK);
				else if (r.latencySeconds >= 0)
					say(string::f("Round trip %.2f ms (%d samples)", r.latencySeconds * 1000,
						(int) std::round(r.latencySeconds * APP->engine->getSampleRate())), false);
				else
					say(string::f("Nothing came back on FROM %d", r.channel + 1), true);
			}
			updateScreen();
		}
		ModuleWidget::step();
	}

	void startTest(AdatModule::Test test, int channel) {
		AdatModule* m = adatModule();
		if (test == AdatModule::Test::CALIBRATE && m->getCalibration(AdatModule::TO, channel).isDefault())
			say(string::f("Calibrate TO %d with a meter first", channel + 1), true);
		else if (!m->startTest(test, channel))
			say("That channel isn't running", true);
	}

	void appendContextMenu(ui::Menu* menu) override {
		AdatModule* m = adatModule();
		typedef std::function<void(ui::Menu*)> Fill;
		auto submenu = [&](const std::string& text, Fill fill) { menu->addChild(createSubmenuItem(text, "", fill)); };
		auto perChannel = [&](const std::string& text, const std::string& label, const std::string& item, std::function<void(int)> action) {
			submenu(text, [=](ui::Menu* menu) {
				if (!label.empty()) menu->addChild(createMenuLabel(label));
				for (int i = 0; i < CHANNELS; i++)
					menu->addChild(createMenuItem(string::f(item.c_str(), i + 1, i + 1), "", [=]() { action(i); }));
			});
		};
		menu->addChild(new ui::MenuSeparator);
		AdatPort::Start start = m->port.getStart();
		menu->addChild(createSubmenuItem("First channel out", string::f("%d", start.out + 1), Fill([=](ui::Menu* menu) { addStartItems(menu, m, AdatModule::TO); })));
		menu->addChild(createSubmenuItem("First channel in", string::f("%d", start.in + 1), Fill([=](ui::Menu* menu) { addStartItems(menu, m, AdatModule::FROM); })));
		menu->addChild(createBoolMenuItem("Master audio module", "",
			[=]() { return m->port.isMaster(); }, [=](bool master) { m->port.setMaster(master); }));

		menu->addChild(new ui::MenuSeparator);
		perChannel("Calibrate TO ES-10", "Needs a multimeter", "TO %d…", [=](int i) {
			createMenu<OutputCalibrationMenu>()->build(m, i);
		});
		perChannel("Calibrate FROM ES-10", "Patch the ES-10's output to the same input first", "FROM %d", [=](int i) {
			startTest(AdatModule::Test::CALIBRATE, i);
		});
		perChannel("Measure round trip", "Patch the ES-10's output to the same input first", "TO %d to FROM %d", [=](int i) {
			startTest(AdatModule::Test::LATENCY, i);
		});
		submenu("Reset calibration", [=](ui::Menu* menu) {
			menu->addChild(createMenuItem("All channels", "", [=]() { m->resetCalibration(); }));
			for (AdatModule::Direction direction : {AdatModule::TO, AdatModule::FROM}) {
				menu->addChild(new ui::MenuSeparator);
				for (int i = 0; i < CHANNELS; i++) {
					adat::Calibration c = m->getCalibration(direction, i);
					menu->addChild(createMenuItem(string::f(direction == AdatModule::TO ? "TO %d" : "FROM %d", i + 1),
						string::f("%.4f, %+.1f mV", c.gain, c.offset * 1000),
						[=]() { m->setCalibration(direction, i, adat::Calibration()); }, c.isDefault()));
				}
			}
		});
		menu->addChild(createMenuItem("Use this calibration for new modules", "", [=]() {
			bool saved = m->saveDefaults();
			say(saved ? "Saved for new modules" : "Couldn't save the calibration", !saved);
		}));
	}
};

} // namespace

Model* modelAdatCv8 = createModel<AdatModule, AdatCv8Widget>("AdatCv8");
