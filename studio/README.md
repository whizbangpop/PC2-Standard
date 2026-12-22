# PC2 Studio

A desktop program for adding PC2 subtitles to a video, written in C++ with Qt 6. It runs on Windows, macOS and Linux.

The video itself is never changed. The result is a `.pc2c` file (and its `.pc2` source) with the same name as the video, because [SPEC.md](../SPEC.md) does not yet say how to store PC2 inside MP4 or MKV files.

## The four tabs

| Tab | Use |
| --- | --- |
| Home | Open a video or subtitles, and watch the result as a player would show it |
| Workspace | Add and edit subtitles, and divide them into scenes |
| Metadata | File details, automatic colours, characters and custom regions |
| Render / Export | Check the whole file, then compile it |

### Adding a subtitle

Click the picture in the Workspace. The region under the pointer lights up before you click. The subtitle starts at the moment of the click, or where the video is paused.

- `top` and `bottom` overlap the corner regions. In the shared part, the click goes to the region whose centre is nearest. Outside every region, it goes to the nearest one.
- A window opens for the character, times and text. The change is checked against the current scene as you type. OK is only available if the change adds no errors. Warnings are shown but do not stop you.
- **Advanced > Override colour** says whether the colour is allowed. PC2 sets colours per character and scene, not per subtitle, so an override applies to that character for the whole scene.
- **Advanced > Custom position**, or simply dragging the subtitle, puts it anywhere. If an existing region already gives that position it is used, and the subtitle snaps to it when close. Otherwise a region named `custom-1`, `custom-2` and so on is added. It is removed again when its subtitle no longer needs it.

To change a subtitle later, double-click it in the list or right-click it in the picture.

### Scenes

The current scene follows the video. **New scene here** starts a scene at the current time and moves later subtitles into it. Scenes cannot overlap, so it offers to end any subtitle that is still showing at the cut.

### Where changes are kept

Every change goes to a temporary file straight away, and only the metadata, a list of scenes and the current scene are held in memory. Your `.pc2` file is written only when you save or export. If the program stops unexpectedly, it offers to recover the temporary file next time.

Saving keeps your comments, but not blank lines or column spacing. A file with lines that cannot be understood is refused, because saving it would lose them.

### Keys

Space plays and pauses, Left and Right move one second, `,` and `.` move one frame, Ctrl+1 to Ctrl+4 switch tabs, and Ctrl+Enter is OK in the subtitle window.

## Building

You need CMake 3.21, a C++17 compiler and Qt 6.4 or later with Qt Multimedia. Qt 6.8 or later is recommended: it plays the same formats on every system through FFmpeg.

```
cmake -S studio -B studio/build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/your-compiler
cmake --build studio/build --config Release
ctest --test-dir studio/build -C Release --output-on-failure
```

On Ubuntu 24.04, Qt comes from the system, so `CMAKE_PREFIX_PATH` is not needed:

```
sudo apt install cmake g++ qt6-base-dev qt6-multimedia-dev libgl1-mesa-dev gstreamer1.0-libav gstreamer1.0-plugins-good gstreamer1.0-plugins-bad
```

To build only the compiler, which has no dependencies, add `-DPC2_BUILD_APP=OFF`.

The [workflow](../.github/workflows/studio.yml) builds, tests and packages the program on all three systems.

## How it is organised

| Folder | Contents |
| --- | --- |
| `core` | The compiler, the editing rules and the temporary file. Standard C++ only |
| `cli` | `pc2cc`, the compiler as a command |
| `app` | The windows |
| `tests` | Tests for the core and the windows, and a comparison with `tools/pc2.py` |

The comparison gives both compilers the examples and hundreds of random files. They must report the same codes on the same lines and write identical bytes. Text is measured with built-in Unicode 15.1 data, so results do not depend on the system.
