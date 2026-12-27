# vcvrack README

The Magpie Utilities plugin, with the Drum CV, CV 8, Capture and Pad Strip modules, is in [magpie](magpie/README.md). They are tools for making multi-layer samples from hardware synthesizers.

## Setup
```sh
export RACK_DIR=~/rack_sdk
export RACK_USER_DIR=~/rack2  # Softlink to ~/Library/Application Support/Rack2/
```


## Plugin Creation
```sh
# Prompts for input:
~/rack_sdk/helper.py createplugin PLUGIN_NAME

# Creates new directory structure with these contents:
#
#   PLUGIN_NAME/
#       Makefile
#       plugin.json.res
#       res/
#       src/
#           plugin.cpp
#           plugin.hpp
#
# Module createion (within the plugin) is the next step.

```

## Module Creation

```sh
cd <plugin directory>
cp ~/repos/vcvrack/res/MyModule.svg res/panel.svg
$RACK_DIR/helper.py createmodule poc res/panel.svg src/MODULE_NAME.cpp

# This does a few things.
#
# *  Adds the new module to plugin.json.
# *  Parses the SVG file to create MODULE_NAME.cpp
#     *  MODULE_NAME.cpp includes the following:
#        *  "MODULE_NAME" class (inherits from Module)
#        *  "MODULE_NAMEWidget" class (inherits from ModuleWidget)
#           *   The constructor includes UI specifics based on the SVG panel.
#        *   Defines a model "modelMODULE_NAME" based on new module and widget classes.
```

You then have to update the plugin.hpp and plugin.cpp files to
consume the new module's model.

Then:
```cpp
// In src/plugin.hpp:

extern Model* modelVcv_poc
```
and:
```cpp
// In the src/plugin.cpp Init() function:

p->addModel(modelVcv_poc);
```

## Building

Docs: https://vcvrack.com/manual/Building

## Moar

```shell
git clone https://github.com/VCVRack/Rack.git
git submodule update --init --recursive
```

Or

```shell
git clone https://github.com/VCVRack/Fundamental.git

cd Fundamental
git submodule update --init --recursive
```

Or

Download and unzip the Rack SDK
https://github.com/ohmtech-rdi/vcv-rack-sdk.git

