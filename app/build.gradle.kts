plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val appVersionName = "26.9.3.1"
val appVersionParts = appVersionName.split(".").map { it.toInt() }
require(appVersionParts.size == 4) { "appVersionName must be STEP_MAJOR.STEP_MINOR.STEP_PATCH.ANDROID_PATCH" }

android {
    namespace = "com.eratverbum.stepbible"
    compileSdk = 34
    ndkVersion = "27.0.12077973"
    defaultConfig {
        applicationId = "com.eratverbum.stepbible"
        minSdk = 26
        targetSdk = 34
        versionCode = appVersionParts[0] * 1_000_000 + appVersionParts[1] * 10_000 +
            appVersionParts[2] * 100 + appVersionParts[3]
        versionName = appVersionName
        externalNativeBuild {
            cmake {
                cppFlags += "-fPIC"
            }
        }
    }
    splits {
        abi {
            isEnable = true
            reset()
            include("arm64-v8a", "x86_64")
        }
    }

    val keystorePath = System.getenv("KEYSTORE_PATH")
    signingConfigs {
        if (keystorePath != null) {
            create("release") {
                storeFile = file(keystorePath)
                storePassword = System.getenv("KEYSTORE_PASSWORD")
                keyAlias = System.getenv("KEY_ALIAS")
                keyPassword = System.getenv("KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            signingConfig = if (keystorePath != null) signingConfigs.getByName("release") else null
            isMinifyEnabled = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
    }
    lint {
        checkReleaseBuilds = false
    }
    aaptOptions {
        ignoreAssetsPattern = ".deb:tmp:lost+found"
    }
    externalNativeBuild {
        cmake {
            path = file("src/main/jni/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.12.0")
    implementation("androidx.appcompat:appcompat:1.6.1")
    implementation("com.google.android.material:material:1.11.0")
    implementation("androidx.constraintlayout:constraintlayout:2.1.4")
    testImplementation("junit:junit:4.13.2")
}
