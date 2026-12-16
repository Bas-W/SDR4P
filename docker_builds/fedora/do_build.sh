#!/bin/bash
set -e
cd /root

# Install dependencies
dnf -y update
dnf install -y gcc gcc-c++ make cmake git \
  rpm-build \
  fftw-devel glfw-devel volk-devel libzstd-devel \
  airspyone_host-devel airspyhf-devel libiio-devel libad9361-iio-devel \
  rtaudio-devel hackrf-devel rtl-sdr-devel portaudio-devel codec2-devel \
  autoconf libtool xxd spdlog-devel 7zip wget1-wget libusbx-devel automake

# Install SDRPlay libraries
case "$(uname -m)" in
  x86_64) SDRPLAY_ARCH=amd64 ;;
  aarch64) SDRPLAY_ARCH=arm64 ;;
  armv7hl|armv7l) SDRPLAY_ARCH=armhf ;;
  *) echo "Unsupported architecture: $(uname -m)" >&2; exit 1 ;;
esac
7z x SDR4P/thirdparty/sdrplay/SDRplay_RSP_API-Linux-3.15.2.run
7z x ./SDRplay_RSP_API-Linux-3.15.2
cp $SDRPLAY_ARCH/libsdrplay_api.so.3.15 /usr/lib64/libsdrplay_api.so
cp inc/* /usr/include/
ldconfig

# Install libperseus
git clone https://github.com/Microtelecom/libperseus-sdr
cd libperseus-sdr
autoreconf -i
./configure --prefix=/usr --libdir=/usr/lib64
make
make install
ldconfig
cd /root

# Install librfnm
git clone https://github.com/AlexandreRouma/librfnm
cd librfnm
git checkout 3e3667939d097f325bd17707c7e9963963799372
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
make -j2
make install
cd /root

# Install libfobos
git clone https://github.com/AlexandreRouma/libfobos
cd libfobos
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
make -j2
make install
cd /root

# Install libhydrasdr
git clone https://github.com/hydrasdr/rfone_host
cd rfone_host
mkdir build
cd build
cmake .. -DCMAKE_INSTALL_PREFIX=/usr -DLIB_SUFFIX=64
make -j2
make install
cd /root

# Install libdlcr
wget https://dragnlabs.com/host-tools/dlcr_host_v0.3.0.zip
mkdir dlcr_host
cd dlcr_host
7z x ../dlcr_host_v0.3.0.zip
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
make -j2
make install
cd /root

# Install liblimesuite
git clone https://github.com/myriadrf/LimeSuite.git
cd LimeSuite
mkdir builddir && cd builddir
cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DLIB_SUFFIX=64 \
  -DENABLE_GUI=OFF -DENABLE_QUICKTEST=OFF -DENABLE_SOAPY_LMS7=OFF
make -j2
make install
ldconfig
cd /root

# Install libbladeRF
git clone --recursive https://github.com/Nuand/bladeRF.git
cd bladeRF
sed -i '/add_subdirectory(utilities)/d' host/CMakeLists.txt
mkdir -p build
cd build
cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_INSTALL_LIBDIR=lib64 \
  -DTAGGED_RELEASE=ON \
  -DTREAT_WARNINGS_AS_ERRORS=OFF \
  -DBUILD_LIBBLADERF_DOCUMENTATION=OFF
make -j2
make install
ldconfig
cd /root

cd SDR4P
rm -rf build
mkdir build
cd build
cmake .. -DOPT_BUILD_BLADERF_SOURCE=ON -DOPT_BUILD_LIMESDR_SOURCE=ON -DOPT_BUILD_SDRPLAY_SOURCE=ON -DOPT_BUILD_NEW_PORTAUDIO_SINK=ON -DOPT_BUILD_M17_DECODER=ON -DOPT_BUILD_PERSEUS_SOURCE=ON -DOPT_BUILD_RFNM_SOURCE=ON -DOPT_BUILD_FOBOSSDR_SOURCE=ON -DOPT_BUILD_HYDRASDR_SOURCE=ON -DOPT_BUILD_DRAGONLABS_SOURCE=ON
make VERBOSE=1 -j2

cd ..
sh make_rpm_package.sh ./build $1