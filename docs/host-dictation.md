# Dictation: what is said appears at the caret

For Android, and only in a build that asks for it.  Speech is read on the
device; nothing is sent anywhere and no sound is kept.

## Building

`-DNEWTON_DICTATION=ON -DNEWTON_DICTATION_SOURCE=<folder>` (default OFF: nothing
of it is built).  Nothing is fetched; the folder is made by hand:

| File in the folder | From |
|---|---|
| `jni/arm64-v8a/libmoonshine.so`, `libonnxruntime.so` | `ai.moonshine:moonshine-voice` 0.1.6, the AAR on Maven Central (unzip it) |
| `moonshine-c-api.h` | github.com/moonshine-ai/moonshine, commit d8d8fa2 |

Moonshine and its English models are MIT licensed (ONNX Runtime too).  Then
build the APK as always: `tools/android/build_apk.py` adds the two libraries,
named in the build's `host/dictation-libs.txt`.

## On the device

The model is Moonshine small streaming, English:
`download.moonshine.ai/model/small-streaming-en/quantized_26_11_02/` (its
`.ort` files, `streaming_config.json`, `tokenizer.bin`), copied to
`<the app's files>/sm-model` (with `adb shell run-as`, so the APK must be
debuggable).  The application asks for the microphone the first time it is to
listen.

## Using it

The button is at the far left of the button bar, beside Extras: a microphone
while off, an ear, white on black, while listening.  Tap to start and to stop;
what was said before the tap is still typed.  It listens on from one
application to another.  (Over the cable, for tests: `adb shell input keyevent
203`, Android's generic button 16, which no keyboard has.)

It stops by itself, and says why once, when the app goes into the background
(the power button and Android's screen timeout included), the Newton sleeps, no
phrase has been finished for 2 minutes, the microphone is taken away, or the
engine fails. It does not start while the Newton is recording; a recording
begun while it listens is silent, and the Newton says so. While another app has
the microphone Android may give silence: that is logged, and the two quiet
minutes end it. Speech holds off the Newton's sleep; silence does not.

The button is a view of the root's just in front of the bar, no child of it,
so packages may add and move the bar's icons.  It sits in what the bar leaves
before its first icon when that is 18 pixels or more (19 at 438 x 584);
otherwise (320 x 480) small over the corner of the first icon's picture.  A
hidden bar has no button, and there is no other way in yet (no Extras icon).

protoTXView pages (NewtWorks') are typed into as well
(`demo/dictationtx.ns`, ctest `host.NewtonDictationTX`).

The model is loaded at the first use and stays in memory until the app ends:
about 320 MB.

## What it does

Only finished phrases are typed, as keys, at the caret, with one space between
them and the words on either side.  With no caret they are kept (at most 200)
with one message.  Nothing said while the caret was in a password line, or a
mail account form was open, is ever typed.

`<files>/dictation.log` (at most 64 KB) has numbers only, never words.  With a
file `<files>/phrases.on` there when listening starts (it is removed at once),
that one dictation's typed phrases go to `<files>/phrases.txt`.

## Files and tests

`src/host/HostDictation.h` (the queue and its rules, the state and the
listener's loop; no Newton or speech in it), `HostDictationNewton.cpp` (typing
and messages, on the newt task), `HostDictation.ns` (the button),
`android/HostSpeech.cpp` (the microphone and the engine),
`src/cmake/Dictation.cmake`.

Ctests, in a desktop build with `-DNEWTON_DICTATION=ON`: `host.Dictation`
(made-up phrases, page and microphone), `host.NewtonDictation`
(`demo/dictation.ns`: phrases into the running Newton) and
`host.NewtonDictationButton`, `.wide` (`demo/dictationbutton.ns`: the button
at 320 x 480 and 438 x 584).  With `NEWTON_DICTATION_TEST` naming the log's
folder, the desktop `newton` has a made-up microphone.  The real listening is
tried only on a device.
