# Building Exult for the Nintendo 3DS

The result is one `.cia` for every model of the 3DS family.

## What you need

- devkitARM, libctru, citro3d, citro2d and the 3DS CMake files (devkitPro)
- SDL 3.4.22 for the 3DS, with `3ds/sdl3-n3ds-audio.patch` applied (sound at 22050 Hz and
  the sound thread on the system core on every model):

  ```sh
  git clone -b release-3.4.22 --depth 1 https://github.com/libsdl-org/SDL SDL3
  git -C SDL3 apply "$PWD/3ds/sdl3-n3ds-audio.patch"
  cmake -S SDL3 -B SDL3-build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake \
    -DCMAKE_BUILD_TYPE=Release -DSDL_TESTS=OFF -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON
  cmake --build SDL3-build && cmake --install SDL3-build
  ```
- zlib, libogg and Tremor (`3ds-zlib`, `3ds-libogg`, `3ds-libvorbisidec`) in
  `$DEVKITPRO/portlibs/3ds`
- a copy of Exult's `expack` built for the computer, in the PATH (it makes the data files)
- `bannertool` and `makerom`, for the package

## Build

```sh
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH=$DEVKITPRO/tools/bin:$DEVKITARM/bin:/path/to/expack:$PATH
P=$DEVKITPRO/portlibs/3ds

autoreconf -i
mkdir build-3ds && cd build-3ds
../configure --host=arm-none-eabi \
  CXXFLAGS="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -O2 -mword-relocations -ffunction-sections -fdata-sections" \
  CPPFLAGS="-I$P/include -I$DEVKITPRO/libctru/include" \
  LDFLAGS="-specs=3dsx.specs -L$P/lib -L$DEVKITPRO/libctru/lib" \
  SDL3_CFLAGS="-I$P/include" SDL3_LIBS="-lSDL3 -lctru -lm" LIBS="-lcitro2d -lcitro3d -lctru -lm" \
  OGG_CFLAGS="-I$P/include" OGG_LIBS="-L$P/lib -lvorbisidec -logg" \
  --disable-tools --disable-exult-studio --disable-timidity-midi --disable-alsa \
  --disable-fluidsynth --disable-mt32emu --with-usecode-debugger=no
make -j4 CPPFLAGS="-I$P/include -I$DEVKITPRO/libctru/include -D_GNU_SOURCE"
cd ..
3ds/make-cia.sh build-3ds exult.cia
```

## Where the 3DS code lives

- `n3ds_gpu.cc/.h`: the picture, drawn by the graphics chip (citro2d / citro3d). Only the
  parts that changed are sent to it.
- `n3ds_hud.cc/.h`: the panel of the second screen (party, buttons, conversation answers)
- `n3ds_kbd.cc/.h`: the second screen itself, with the touch keyboard
- `n3ds_heap.cc`: memory set-up (stack, linear heap, application heap)
- `n3ds_fs.cc/.h`: files. Small ones are kept in memory and big ones are read in blocks,
  because opening a file on the SD card is slow and few can be open at a time. The game
  being played is kept in one file.
- `exult.cc`: start-up, buttons, pointer, and swapping the screens
- `imagewin/imagewin.cc`: the window and its layers

`README-3DS.txt` describes the files on the SD card and the controls.
