// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#pragma once
#include "plugin.hpp"

/** Our flat jack, in the color of what it carries. */
struct Jack : app::SvgPort {
	Jack(const std::string& file) {
		setSvg(Svg::load(asset::plugin(pluginInstance, file)));
		shadow->opacity = 0.f;
	}
};
struct TriggerJack : Jack { TriggerJack() : Jack("res/JackTrigger.svg") {} };
struct SendingJack : Jack { SendingJack() : Jack("res/JackSending.svg") {} };
struct VelocityJack : Jack { VelocityJack() : Jack("res/JackVelocity.svg") {} };
struct AudioJack : Jack { AudioJack() : Jack("res/JackAudio.svg") {} };
