"Listen for verses" uses the files in this folder. They work without internet, and no sound is saved or sent anywhere.

laycue-listen   Laycue's own small program (GPL 2 or later, like the rest of Laycue).
libvosk         Vosk speech recognition 0.3.45 (0.3.44 on macOS), https://alphacephei.com/vosk, Apache License 2.0.
model           Vosk small English (US) model, Apache License 2.0.
TinyASR         Speech recognition by Telegram, https://github.com/dkaraush/tinyasr, Apache License 2.0. It is built into
                laycue-listen.
words/english.tzf
                TinyASR's English voice file, Apache License 2.0. Trained mostly on YODAS (ESPnet, CC BY 3.0),
                https://huggingface.co/datasets/espnet/yodas3
words/silero_vad.onnx
                Silero VAD, which tells speech from silence, https://github.com/snakers4/silero-vad, MIT License.
libgcc_s_seh-1, libstdc++-6, libwinpthread-1 (Windows only)
                Runtime libraries that come with Vosk: GCC runtime (GPL 3 with the GCC Runtime Library Exception)
                and winpthreads (MIT and BSD).
