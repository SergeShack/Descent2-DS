// Descent2-DS: D2X-Rebirth for the Retroid Pocket Duo Lite.
// Native side: src/main/cpp/CMakeLists.txt (SDL2, SDL2_mixer, PhysFS and the
// engine, all from source). Java: SDL's android-project glue plus ours.

plugins {
    id("com.android.application")
}

val repoRoot = rootProject.projectDir
val sdlJava = repoRoot.resolve("third_party/SDL/android-project/app/src/main/java")

android {
    namespace = "io.github.sergeshack.descent2ds"
    compileSdk = 37
    buildToolsVersion = "36.0.0"
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "io.github.sergeshack.descent2ds"
        minSdk = 26
        targetSdk = 34
        versionCode = 1
        versionName = "0.1.0-stage1"
        ndk { abiFilters += listOf("arm64-v8a") }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DANDROID_STL=c++_shared")
                // engine flags are set in CMakeLists.txt; Release keeps -O2 sane in debug APKs too
                arguments += listOf("-DCMAKE_BUILD_TYPE=Release")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            java.srcDirs(sdlJava)
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    packaging { jniLibs { useLegacyPackaging = false } }

    lint { abortOnError = false; checkReleaseBuilds = false }
}
