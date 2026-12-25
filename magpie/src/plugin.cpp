// Copyright (c) 2026 Jeremy Ellington
// SPDX-License-Identifier: MIT

#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelPadStrip);
	p->addModel(modelCv8);
	p->addModel(modelDrumCv);
	p->addModel(modelCapture);
}
