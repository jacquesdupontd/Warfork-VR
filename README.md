# Warfork VR

The free arena shooter [Warfork](https://github.com/TeamForbiddenLLC/warfork-qfusion), in VR on Meta Quest 3, running on the headset by itself.

![Playing a match in the headset](docs/img/play.jpg)

I played Warsow a very long time ago, and when I saw its fork Warfork I had the crazy idea of bringing it to VR. I didn't think it would turn out this good.

**More about it on [port0r.com](https://port0r.com)**

## What you get

- Real stereo 3D through OpenXR, with the gun in your right hand
- The original movement, with strafe jumps, dashes and wall jumps
- A Controls page where you can remap every button and choose smooth or notch turning
- A Solo mode against bots
- Online play, with our **Port0r VR** server waiting for players

## Install

The app is small because it does not contain the game. You need the free Steam version of Warfork on a computer, and you copy its files to the headset once.

Follow [INSTALL.md](INSTALL.md), then get the APK from the [latest release](../../releases/latest).

## Play online

Open **Play**, and pick **Port0r VR**. Servers that show "yes" in the Steam column will refuse a headset player, so choose one that shows "no".

![Port0r VR in the server browser](docs/img/servers.jpg)

## Default controls

| Controller | In game |
| --- | --- |
| Left stick | Move |
| Right stick | Turn |
| Right trigger | Fire |
| Left trigger | Dash and wall jump |
| A or right grip | Jump |
| B | Crouch and slide |
| Y | Next weapon |
| X | Scores |
| Left grip and right stick | Quarter turn |
| Left stick click | Turn around |
| Menu button | Game menu |

Hold the Meta button to recenter. Everything can be changed in **Controls**.

## Build it

On macOS with the Android SDK and NDK 27:

```sh
tools/fetch_deps.sh      # OpenXR loader and Tracy headers
tools/pack_data.sh       # game data, used by the build and by the development install
tools/build_apk.sh       # development APK
tools/deploy.sh          # install on the headset with the data
```

There is also a way to test on a Mac without a headset. The development notes are in [docs/DEVELOPMENT.fr.md](docs/DEVELOPMENT.fr.md) (in French).

## Thank you

- [Team Forbidden](https://github.com/TeamForbiddenLLC/warfork-qfusion) for Warfork
- Chasseur de Bots for Warsow
- Victor Luchitz and the Qfusion authors for the engine
- id Software for the Quake II engine it all comes from
- The people behind OpenXR, AngelScript, SDL, libRocket, OpenAL Soft, curl, zlib, FreeType, Ogg and Vorbis

The full list is in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

## License

The source code is under the [GNU GPL version 2](LICENSE). The game data is not part of this repository and belongs to its authors, see the [Warfork license](https://github.com/Warfork/license).

This is a fan port made by Port0r. It is not an official Team Forbidden release.
