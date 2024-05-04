# vcvrack README

## Setup
```sh
export RACK_DIR=~/rack_sdk
export RACK_USER_DIR=~/rack2  # Softlink to ~/Library/Application Support/Rack2/
```


## Plugin Creation
```sh
~/rack_sdk/helper.py createplugin <new plugin directory>
```

## Module Creation
```sh
cd <plugin directory>
cp ~/repos/vcvrack/res/MyModule.svg res/panel.svg
~/rack_sdk/helper.py createmodule poc res/panel.svg src/poc.cpp
```

Then:
```cpp
// src/plugin.hpp
extern Model* modelVcv_poc
```
and:
```cpp
// src/plugin.cpp: Init() function
p->addModel(modelVcv_poc);
```

Docs: https://vcvrack.com/manual/Building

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


``` shell
# Don't set this when developing with Eurorack Blocks. It has it's own version
# in subumodules directory.
export RACK_DIR='/Users/jme/rack_sdk'

$RACK_DIR/helper.py createmodule cvc_poc res/panel.svg src/cvc_poc.cpp
```

