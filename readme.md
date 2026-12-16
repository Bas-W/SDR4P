# SDR++++, an SDR++ expansion

<img src="./wiki/UI_Screenshot_1.png" width="800"/>  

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
        * Some of the controls for eg. the waterfall display can now be found in a dedicated settings menu via the new
          settings menu system.  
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

## Installing

### Windows

Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
and extract to the directory of your choice.

### Linux

**IMPORTANT: Not all third-party libraries are available via package managers.**  
**You may need to install the required library for you SDR-module manually.**

#### Debian-based (Ubuntu, Mint, etc)

* Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
  and extract to the directory of your choice.

* Install the package

Example (Ubuntu resolute)

```sh
sudo apt install path/to/sdr4p_ubuntu_resolute_amd64.deb
```

#### RPM-based (Fedora, etc)

* Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
  and extract to the directory of your choice.

* Install the RPM-package

Example (Fedora 45, x86_64):

```sh
sudo dnf install path/to/sdr4p_fedora_45_amd64.rpm
```

#### Modules requiring manual installation

Some modules require libraries which are not available via the package manager, these need to be installed manually.

| Module            | Library        | Debian/Ubuntu       | Fedora              |
|-------------------|----------------|---------------------|---------------------|
| bladerf_source    | libbladeRF     | Package Manager     | Manual installation |
| limesdr_source    | LimeSuite      | Package Manager     | Manual installation |
| sdrplay_source    | SDRplay API    | Manual installation | Manual installation |
| perseus_source    | libperseus-sdr | Manual installation | Manual installation |
| rfnm_source       | librfnm        | Manual installation | Manual installation |
| fobossdr_source   | libfobos       | Manual installation | Manual installation |
| hydrasdr_source   | libhydrasdr    | Manual installation | Manual installation |
| dragonlabs_source | libdlcr        | Manual installation | Manual installation |

### Android

Download the latest release from the [releases page](https://github.com/Bas-W/SDR4P/releases)
and install the .apk file.  
Depending on your android version, you may have to allow apps to be installed from external sources.

## Building From source

See the [build instructions](./wiki/building.md).

# Modules

This fork contains the same modules as the upstream version.  
Please
see [github.com/AlexandreRouma/SDRPlusPlus#module-list](https://github.com/AlexandreRouma/SDRPlusPlus#module-list) for
more detailed information.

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
