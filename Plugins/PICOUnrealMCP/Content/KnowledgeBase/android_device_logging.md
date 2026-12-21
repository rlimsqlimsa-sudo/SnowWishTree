# Android Device Logging

This document stores PICO Android device logging and runtime console-command
knowledge used by `PICOUnrealMCP` runtime diagnostics.

## PICO Device Log Verbosity

Before collecting runtime logs from a PICO device with `adb logcat`, enable the
device log tag verbosity:

```text
adb shell "setprop persist.log.tag V"
```

Without this property, many engine-side Unreal logs do not appear in logcat even
when the code uses UE logging macros. This affects useful built-in diagnostics
from engine plugins such as OpenXR HMD. For example, UE 5.8 logs this warning
from `OpenXRHMD.cpp` when an `EControllerHand` value does not map to a user
path:

```text
UE_LOGF(LogHMD, Warning, "GetCurrentInteractionProfile failed because that EControllerHandValue %i does not map to a user path!", int(Hand));
```

When a PICO workflow depends on device-side Unreal or OpenXR diagnostics, run
the property command before clearing logcat, launching the app, and collecting
the bounded log snapshot.

## Debug UE Console Commands Over ADB

Unreal provides built-in console commands for changing log category verbosity
and many console variables at runtime. On Android development builds, adb can
inject a command through an activity broadcast:

```text
adb shell "am broadcast -a android.intent.action.RUN -e cmd 'Log LogHMD All'"
```

Generic template:

```text
adb shell "am broadcast -a android.intent.action.RUN -e cmd '<UE console command or CVar assignment>'"
```

In UE 5.8, this Android broadcast path is a non-Shipping diagnostic path by
default. `GameActivity.onStart()` registers `ConsoleCmdReceiver` only when
`IS_SHIPPING_CONFIG` is false. Shipping builds therefore do not receive
`android.intent.action.RUN` console-command broadcasts unless the engine or app
template has been intentionally customized.

Relevant engine files:

```text
Engine/Build/Android/Java/src/com/epicgames/unreal/GameActivity.java.template
Engine/Build/Android/Java/src/com/epicgames/unreal/ConsoleCmdReceiver.java
Engine/Source/Runtime/Launch/Private/Android/LaunchAndroid.cpp
```

Use this as a device-debugging shortcut when a specific UE log category needs
more detail after the app is already running. For OpenXR controller, session, or
HMD diagnostics, `LogHMD` is often the relevant engine category. Replace
`LogHMD` with the category being investigated and replace `All` with the needed
verbosity level.

The same debug broadcast mechanism can set ordinary runtime CVars. For example:

```text
adb shell "am broadcast -a android.intent.action.RUN -e cmd 'xr.OpenXRFBFoveationLevel 1'"
```

This is a general debug command-delivery path, not the recommended product
runtime API. If a developer wants a runtime feature switch in the application,
use UE's normal Blueprint or C++ path instead, such as Blueprint `Execute
Console Command`, `APlayerController::ConsoleCommand`, or direct C++
`IConsoleManager` / `IConsoleVariable::Set` usage. Still check the CVar flags
and the feature's initialization timing; some OpenXR/rendering CVars are
read-only or effectively startup-only after the relevant resources are
initialized.

Shipping has separate compile-time gates for console, exec-command, and
logging behavior, such as `bUseConsoleInShipping` /
`ALLOW_CONSOLE_IN_SHIPPING`, `bUseExecCommandsInShipping` /
`UE_ALLOW_EXEC_COMMANDS_IN_SHIPPING`, and `bUseLoggingInShipping` /
`USE_LOGGING_IN_SHIPPING`. Do not build production functionality around the adb
broadcast path just because the same command works in a Development test
package.

This command changes UE's runtime category verbosity. It does not replace
`persist.log.tag`; use both when diagnosing missing PICO device logs because the
Android property controls whether the device log system emits the messages to
logcat, while the UE console command controls how much the Unreal category
produces.

Recommended order:

```text
adb shell "setprop persist.log.tag V"
adb logcat -c
# launch or relaunch the Unreal app
adb shell "am broadcast -a android.intent.action.RUN -e cmd 'Log LogHMD All'"
adb logcat
```

`persist.log.tag` is a device property, not a project setting. Treat changing it
as a device diagnostic setup step and mention it in logs or final results when
it was required for a capture.
