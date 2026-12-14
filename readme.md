# SDR++++, an SDR++ expansion

<img src="./wiki/UI_Screenshot_1.png" width="600"/>  

## Features
**Features added by this fork:**
* Audio analyzer [WIP]
  * Waveform display
  * FFT display
  * Waterfall display
  * GPU rendering
* Improved bookmarks
  * Bookmarks displayed on FFT / waterfall plot now stack instead of overlapping
  * Bookmark color can be customized
* Bandplan Explorer
  * Displays list of all bands in the currently displayed bandplan
  * The selected VFO can be tuned to the start or end frequency of a band by clicking them in the table
* VFO
  * The VFO indicator now displays its name
  * The VFO indicator is colored more clearly
  * The VFO bandwidth indicator visibility is improved
* Main window
  * Side panels
    * Added right side panel
    * Left and right side panels can be closed separately
    * Widgets can be displayed in either side panel
  * Menu bar
    * The controls at the top of the display are now contained in a menubar
    * The name of the currently selected VFO is now displayed in the menu bar
  * Settings menu
    * A system to allow settings to be added to a central menu has been added
    * Some of the controls for eg. the waterfall display can now be found in a dedicated settings menu via the new settings menu system.  
      This will allow the side panels to be cleaned up in the future
* FFT / waterfall plot
  * Added ability to zoom using CTRL + mouse wheel
* Android
  * Small tweaks have been made to sizing and layout to better suit mobile devices

**SDR++ features:**
* Multi VFO
* Wide hardware support (both through SoapySDR and dedicated modules)
* SIMD accelerated DSP
* Cross-platform (Windows, Linux, MacOS and BSD)
* Full waterfall update when possible. Makes browsing signals easier and more pleasant
* Modular design (easily write your own plugins)

<img src="./wiki/UI_Screenshot_2.png" width="400"/>  

*Bandplan explorer and settings menu*

## User Manual
See the [manual](./wiki/manual.md) for information regarding controls and usage of this software.

## Installation
### Pre-built
Pre-built binaries for various platforms are available via the [releases page](https://github.com/Bas-W/SDR4P/releases).

#### Windows
Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
and extract to the directory of your choice.

#### Linux
##### Debian-based (Ubuntu, Mint, etc)
Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
and extract to the directory of your choice.

Then, use apt to install it:

```sh
sudo apt install path/to/sdr4p_debian_amd64.deb
```

**IMPORTANT: You must install the drivers for your SDR module.
Follow instructions from your manufacturer as to how to do this on your particular distro.**

#### Android
Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
and install the .apk file.  
Depending on your android version, you may have to allow apps to be installed from external sources.

### From source
See the build instructions at https://github.com/AlexandreRouma/SDRPlusPlus

## Goal
This fork serves as a place to keep my modifications to SDR++, mostly UI/UX related.

## Credits
[Alexandre Rouma](https://github.com/AlexandreRouma), developer of SDR++.

See [the SDR++ repo](https://github.com/AlexandreRouma/SDRPlusPlus) for a full list of upstream contributors.

### Libraries used
* [ImPlot](https://github.com/epezent/implot)
* [Tracy Profiler](https://github.com/wolfpld/tracy)

### Libraries used upstream

* [SoapySDR (PothosWare)](https://github.com/pothosware/SoapySDR)
* [Dear ImGui (ocornut)](https://github.com/ocornut/imgui)
* [json (nlohmann)](https://github.com/nlohmann/json)
* [rtaudio](http://www.portaudio.com/)
* [Portable File Dialogs](https://github.com/samhocevar/portable-file-dialogs)
