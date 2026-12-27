# Pexel Camera

A Pebble watchapp that shows the viewfinder of the Pixel Camera app and controls its shutter and zoom. A companion Android app uses an accessibility service to capture the camera screen, send it to the watch, and press the camera's buttons when you press the watch's.

## Requirements

- A Pixel with the stock Pixel Camera app
- A Pebble Round 2 (gabbro), Pebble Time 2 (emery) or Pebble 2 Duo (flint, black and white). Only Round 2 has been tested on a real watch.
- The Pebble app (Core) 1.0.7.7 or later

## Setup

1. Download the `.apk` and `.pbw` from [Releases](https://github.com/saitota/pebbleapps/releases?q=pexel-camera) on the phone. Install the APK, then open the pbw with the Pebble app to install the watchapp.

   To build and install both from source instead, connect the phone over USB and run `task install` in `pexel-camera/`. An APK from Releases and one built from source are signed with different keys, so uninstall one before installing the other.

2. Open Pexel Camera from the phone's app list. It opens the accessibility settings, where you turn on Pexel Camera. If Android blocks it the first time, choose "Allow restricted settings" in the app info, then turn it on again.

## Usage

Unlock the phone, hold it upright, and open Pexel Camera from the watch's app list. Pixel Camera opens on the phone and the viewfinder appears on the watch. For 4 seconds after the first image arrives, the viewfinder dims and each button's function is shown next to it. Pressing any button hides this right away. On black-and-white watches the guide is on a black background.

| Button | Action |
|---|---|
| Up | Zoom in |
| Down | Zoom out |
| Select | Shutter. The watch vibrates briefly when the photo is taken. |
| Hold Select | Switches between fitting the whole photo in the circle (default) and filling the screen |
| Back | Exit |

## Files

| File | Contents |
|---|---|
| `watch/src/c/main.c` | The watchapp. Receives and shows images, and sends button presses to the phone. |
| `watch/package.json` | Watchapp settings (target platforms, messageKeys) |
| `android/.../CameraA11yService.kt` | Opens the camera, captures the viewfinder, presses the shutter and zoom. The only place that holds Pixel Camera's view IDs. |
| `android/.../FrameRenderer.kt` | Lays out the viewfinder image for the watch's screen and packs it |
| `android/.../WatchListenerService.kt` | Talks to the watch: keeps sending images and receives button presses |
| `android/.../Framing.kt` | Which part of the screen to crop and where to put it on the watch |
| `android/.../Protocol.kt` | messageKeys and STATUS numbers. They must match `watch/package.json`, which `ProtocolTest` checks. |
| `android/.../FrameEncoder.kt` | Packs images as 2-bit gray for color watches and 1-bit for black and white |
| `android/.../MainActivity.kt` | Opens the settings if accessibility is off; otherwise says it is ready and closes |
| `PLAN.md` | Implementation plan and results on real devices (in Japanese) |
| `Taskfile.yml` | Build, test, install and publish |

## Build and test

| Command | What it does |
|---|---|
| `task test` | Runs the unit tests |
| `task build` | Builds the watchapp and the APK |
| `task install` | Installs both through the phone connected over USB |
| `task emulator PLATFORM=flint` | Runs in the emulator (gabbro by default) |
| `task keystore` | Creates the APK signing key in `~/.config/pexel-camera/` (once) |
| `task publish NOTES="..."` | Publishes the signed APK and the pbw as a GitHub release, using the version in `watch/package.json` |

## Limitations

- A Pixel Camera update that changes its view IDs can break capturing or pressing buttons.
- The phone must be unlocked and upright.
- If the watchapp and the Android app use different protocol versions, the watch shows "Update the watch and phone apps".
- If accessibility is off, the watch shows "Turn on Pexel Camera on phone".
- Opening the watchapp brings Pixel Camera to the front on the phone. No images are sent while another app is in front.
- If Pixel Camera leaves the screen while the watchapp is open, for example because you opened Photos or locked the phone, the watch vibrates once after about 1 second and shows "Camera closed" in place of the last image. While that message is shown, Select opens Pixel Camera on the phone again instead of taking a photo. The message stays until images arrive again.
- The watch gets 1 or 2 images per second.

## Privacy

The Android app has no `INTERNET` permission. Screen images are sent only to the watch.
