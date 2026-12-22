# Install Warfork VR on Meta Quest 3

You need a Quest 3 in developer mode, a computer, and the free Steam version of Warfork.

1. Install Warfork from Steam on your computer.
2. Install `Port0r-WarforkVR-v0.1.0-quest3.apk` on the headset with [SideQuest](https://sidequestvr.com) or `adb install`.
3. Start the game once on the headset. It closes by itself because the game files are not there yet, and this creates its folder.
4. On your computer, open the Warfork folder (in Steam, right-click Warfork, Manage, Browse local files) and find the `basewf` folder.
5. Copy everything inside `basewf` to `Android/data/io.port0r.warforkvr/files/basewf/` on the headset, with the SideQuest file manager or with adb:

```
adb push "PATH/TO/Warfork/basewf/." /sdcard/Android/data/io.port0r.warforkvr/files/basewf/
```

6. Start the game again. To play online, pick the **Port0r VR** server.

Many servers in the list require Steam and will disconnect a headset player, so choose Port0r VR.

More about Port0r on https://port0r.com
