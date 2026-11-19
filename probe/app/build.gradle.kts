// Descent2-DS stage 0: a dual-screen probe for the Retroid Pocket Duo Lite.
// SDL2 (third_party/SDL, built from source by CMake) drives the top screen
// with an OpenGL ES 1.x context, as DXX-Rebirth uses with sdl2=1 opengles=1.
// The bottom screen gets a SurfaceView whose Surface is drawn from the same
// EGL context on the SDL thread (src/main/cpp/probe.c).

plugins {
    id("com.android.application")
}

val repoRoot = rootProject.projectDir.parentFile
val sdlJava = repoRoot.resolve("third_party/SDL/android-project/app/src/main/java")

android {
    namespace = "io.github.sergeshack.descent2ds.probe"
    compileSdk = 37
    buildToolsVersion = "36.0.0"
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "io.github.sergeshack.descent2ds.probe"
        minSdk = 26
        targetSdk = 34
        versionCode = 1
        versionName = "0.0.1-probe"
        ndk { abiFilters += listOf("arm64-v8a") }
        externalNativeBuild {
            cmake { arguments += listOf("-DANDROID_STL=c++_static") }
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

    // Uncompressed and page-aligned (16 KB pages on Android 15+).
    packaging { jniLibs { useLegacyPackaging = false } }

    lint { abortOnError = false; checkReleaseBuilds = false }
}
