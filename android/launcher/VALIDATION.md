# Android launcher and controller validation

Build with JDK 17, Android SDK 35 and NDK 27.2.12479018:

```sh
cd android/launcher
./gradlew assembleDebug
```

The local build attempt on 2026-11-29 stopped during configuration because
Android SDK was not installed/configured. No APK or device test is claimed.

Device checks still required:

- Import a PC Vice City root from the Android document picker. Verify that
  nested directories copy, the UI stays responsive and the game starts.
- Import an invalid root, cancel the picker, and simulate a copy failure.
  The previous installation must remain usable. If replacement rollback fails,
  the previous files remain in `ViceCity.backup` in the app's external files.
- Restart the launcher: deadzone, sensitivity, vibration and screen-awake
  preferences must persist and apply when starting the game.
- Navigate the launcher with D-pad and A. Observe button names and stick/trigger
  readings in the diagnostic area. Exercise sliders with D-pad left/right.
- Test USB and Bluetooth Xbox/PlayStation-compatible SDL-mapped controllers:
  movement, camera, D-pad, face buttons, shoulders, both triggers, stick clicks,
  pause/menu, and rumble. Release triggers slowly through their full range.
- Disconnect the primary controller with buttons held, reconnect it, and repeat
  with a second controller connected. Check for stuck input and primary handover.
- Check sensitivity endpoints (25/200%) and deadzone endpoints (0/40%).
- Turn screen-awake and vibration off, restart gameplay and check both settings.

SDL mappings determine compatibility; arbitrary unmapped controllers may need
entries in gamecontrollerdb.txt. Physical controller coverage is not yet verified.
