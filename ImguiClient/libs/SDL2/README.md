# SDL2 for the ImGui client on macOS

This is SDL 2.32.10, built as a static library from the [official source release](https://www.libsdl.org/release/SDL2-2.32.10.tar.gz) (SHA-256 `5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165`). Audio is disabled because this client only uses SDL for controllers. `lib/libSDL2.a` contains x86_64 and arm64 slices and targets macOS 12.0. SDL is distributed under the zlib license in `LICENSE.txt`.

The standalone Xcode project links this archive directly. Homebrew SDL2 is unnecessary. The client builds with Xcode alone. The following instructions are only for maintainers replacing this archive.

To reproduce the library with CMake and Xcode command-line tools:

```sh
cmake -S SDL2-2.32.10 -B sdl-build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES='x86_64;arm64' -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
  -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_AUDIO=OFF \
  -DCMAKE_INSTALL_PREFIX="$PWD/sdl-install"
cmake --build sdl-build --parallel
cmake --install sdl-build
```

Replace `include/SDL2` and `lib/libSDL2.a` with the corresponding files from `sdl-install`. Linux and Windows need libraries built for those platforms; this archive is macOS-only.
