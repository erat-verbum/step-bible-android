# STEP Bible for Android

[![License](https://img.shields.io/badge/License-BSD_3--Clause-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-android-3DDC84.svg)](https://www.android.com)
[![API](https://img.shields.io/badge/minSdk-26-8A2BE2.svg)](app/build.gradle.kts)
[![Target](https://img.shields.io/badge/targetSdk-34-8A2BE2.svg)](app/build.gradle.kts)
[![Kotlin](https://img.shields.io/badge/kotlin-1.9-7F52FF.svg)](app/build.gradle.kts)

Native Android wrapper for [STEP Bible](https://www.stepbible.org/) — embeds the full STEP Bible server (Tomcat + JVM) inside the app and renders it through a tabbed WebView UI.

<p align="center">
  <img src="docs/screenshots/main-view.png" alt="Main view" width="200"/>
  <img src="docs/screenshots/tab-overview.png" alt="Tab overview" width="200"/>
  <img src="docs/screenshots/lookup-multi.png" alt="Multi-version lookup" width="200"/>
  <img src="docs/screenshots/share-menu.png" alt="Share menu" width="200"/>
</p>

## Table of Contents

- [Requirements](#requirements)
- [Features](#features)
- [Tech stack](#tech-stack)
- [Architecture](#architecture)
- [Build](#build)
- [Tests](#tests)
- [Project structure](#project-structure)
- [Known limitations](#known-limitations)
- [Contributing](#contributing)
- [License](#license)
- [Acknowledgments](#acknowledgments)

## Requirements

- **Android 8.0+** (API 26, minSdk) — Android 14 (API 34, targetSdk)
- **~1 GB** free storage for the APK, bundled JRE, and STEP Bible data (extracted on first launch)
- **Internet** is only needed for external links; STEP Bible data is bundled in the APK and extracted on first launch
- **Permissions:** `INTERNET` (local server communication), `ACCESS_NETWORK_STATE` (fail fast on external requests when offline), `FOREGROUND_SERVICE`, `FOREGROUND_SERVICE_SPECIAL_USE` (keep the local server alive while running)

## Features

- **Embedded STEP Bible server** — Bundles the STEP Bible Tomcat server via JNI + JVM; works fully offline
- **Tabbed browsing** — Open multiple passages simultaneously with a desktop-style tab bar
- **Tab overview** — Grid view of all open tabs with live WebView thumbnails
- **Share-to-lookup** — Select any Bible reference from another app and open it directly in STEP via "Look up in ESV" or "Look up in ESV, SBLG, THOT" share targets
- **Dark theme** — Automatic DayNight theme with WebView `FORCE_DARK` support
- **Session persistence** — Tabs and navigation state survive process death and rotation
- **Navigation controls** — Back/forward with long-press history popup, reload
- **File downloads** — Download via Android `DownloadManager`
- **Multi-architecture** — Ships JRE for both `arm64-v8a` and `x86_64`

## Tech stack

| Layer | Technology |
|-------|-----------|
| Language | Kotlin + C (JNI stub) |
| UI | Android Views, WebView, Material Components |
| Build | Gradle Kotlin DSL, CMake (native) |
| Server | Embedded Tomcat 8.5 inside JVM 17 (PojavLauncher JRE) |
| JavaScript | Kotlin `@JavascriptInterface` bridge |
| Minification | Disabled (`isMinifyEnabled = false` in `app/build.gradle.kts`) |
| Native libs | CMake + NDK 27 |

## Architecture

```
┌──────────────────────────────────────┐
│  Kotlin App (MainActivity)           │
│  ┌────────────────────────────────┐  │
│  │  WebView UI (tabbed browser)   │  │
│  ├────────────────────────────────┤  │
│  │  C JNI Stub (step_jvm_stub)    │  │
│  ├────────────────────────────────┤  │
│  │  JVM (PojavLauncher JRE 17)    │  │
│  ├────────────────────────────────┤  │
│  │  Tomcat Server (STEP Bible)    │  │
│  └────────────────────────────────┘  │
└──────────────────────────────────────┘
```

The C JNI stub (`app/src/main/jni/step_jvm_stub.c`) loads `libjvm.so` from the bundled JRE, creates a JVM instance, and starts the STEP Bible Tomcat server. The Kotlin frontend polls for server readiness, then loads the local server URL in a tabbed WebView.

## Build

### Prerequisites

- Linux (or macOS with modifications)
- ~4 GB free disk space (JDK, Android SDK, JRE, STEP data)
- Android 8.0+ emulator or device for testing

### Quick build

```bash
./build.sh build
```

This downloads/verifies **JDK 21** and **Android SDK**, downloads the STEP Bible `.deb` and **JRE 17** (PojavLauncher) matching `appVersionName` in `app/build.gradle.kts`, extracts everything, compiles the Java bootstrap, and produces a debug APK at `app/build/outputs/apk/debug/`.

### Phased build

```bash
./build.sh setup        # Install JDK, Android SDK, Gradle
./build.sh download     # Download STEP .deb and JRE tarballs
./build.sh extract      # Extract assets into app/src/main/assets/
./build.sh build        # Compile and package APK
```

### Run on emulator

```bash
./build.sh setup
./build.sh system-image  # Download Android 34 x86_64 system image
./build.sh build
./build.sh run           # Start emulator, install APK, launch app
```

### Clean

```bash
./build.sh clean
```

## Tests

```bash
./gradlew :app:testDebugUnitTest
```

Unit tests cover Bible reference parsing (`parseReference`, `extractBibleReference`) and URL rewriting (`rebuildUrl`). Tests are written with JUnit 4 and located in `app/src/test/`.

## Project structure

```
├── app/
│   ├── src/
│   │   ├── main/
│   │   │   ├── java/com/eratverbum/stepbible/
│   │   │   │   ├── MainActivity.kt          # Tabbed WebView browser UI + server lifecycle
│   │   │   │   ├── StepServerService.kt     # Foreground service keeping server process alive
│   │   │   │   ├── JVMStub.kt               # Native JVM loader binding (JNI)
│   │   │   │   ├── TarExtractor.kt          # First-launch asset extraction from APK
│   │   │   │   └── ServerState.kt           # Global server state holder
│   │   │   ├── jni/
│   │   │   │   ├── step_jvm_stub.c          # C JNI: loads libjvm, starts Tomcat
│   │   │   │   ├── jar_reader.c/.h          # Reads bootstrap classes from JAR
│   │   │   │   └── CMakeLists.txt
│   │   │   ├── res/                        # Layouts, themes, drawables, colors
│   │   │   └── AndroidManifest.xml
│   │   └── test/                           # Unit tests (JUnit 4)
│   └── build.gradle.kts
├── .github/workflows/build-release.yml      # Tag-triggered signed release workflow
├── step-bootstrap/                          # Java bootstrap for STEP server
├── build.sh                                 # One-click build script
├── docs/screenshots/                        # App screenshots
└── README.md
```

## Known limitations

- **Only ASCII book names** — The `extractBibleReference` regex matches `[A-Z][a-z]+`, so non-ASCII (e.g., "Génesis") and all-lowercase (e.g., "john 3:16") book names are not recognized
- **Multi-word book names** — Books with internal lowercase words (e.g., "Song of Solomon") may produce inaccurate results from `extractBibleReference`
- **No automatic JVM recovery** — If the embedded JVM has already been created and then dies, the app prompts for a restart; if the server is simply down when returning to the app, it restarts automatically
- **Single-architecture build** — Both `arm64-v8a` and `x86_64` JREs are shipped (not armeabi-v7a)

## Contributing

Bug reports and pull requests are welcome. When reporting issues, please include:

- Android version and device/emulator model
- Steps to reproduce
- Relevant logcat output

## License

This project is licensed under the **BSD 3-Clause License** — see [LICENSE](LICENSE).

STEP Bible software is [BSD 3-Clause](https://stepbibleguide.blogspot.com/p/copyrights-licences.html) licensed (© Tyndale House / STEPBible.org).

## Acknowledgments

- **[STEP Bible](https://www.stepbible.org/)** — The open-source Bible study platform by Tyndale House and STEPBible.org
- **[PojavLauncher](https://github.com/PojavLauncherTeam/android-openjdk-build-multiarch)** — JRE builds for Android
- **[CrossWire Bible Society](https://www.crosswire.org/)** — JSword library and Bible modules
