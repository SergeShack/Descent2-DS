import java.util.Properties

// Descent2-DS: D2X-Rebirth for the Retroid Pocket Duo Lite.
// Native side: src/main/cpp/CMakeLists.txt (SDL2, SDL2_mixer, PhysFS and the
// engine, all from source). Java: SDL's android-project glue plus ours.

plugins {
    id("com.android.application")
}

val repoRoot = rootProject.projectDir
val sdlJava = repoRoot.resolve("third_party/SDL/android-project/app/src/main/java")

/* the licenses of everything in the APK, from the fetched sources, as assets/licenses/ */
val licenseAssets = layout.buildDirectory.get().asFile.resolve("generated/license-assets")
val copyLicenses by tasks.registering(Copy::class) {
    into(licenseAssets.resolve("licenses"))
    from(repoRoot.resolve("third_party/dxx-rebirth/COPYING.txt")) { rename { "DXX-Rebirth-COPYING.txt" } }
    from(repoRoot.resolve("third_party/SDL/LICENSE.txt")) { rename { "SDL2-LICENSE.txt" } }
    from(repoRoot.resolve("third_party/SDL_mixer/LICENSE.txt")) { rename { "SDL2_mixer-LICENSE.txt" } }
    from(repoRoot.resolve("third_party/SDL_image/LICENSE.txt")) { rename { "SDL2_image-LICENSE.txt" } }
    from(repoRoot.resolve("third_party/physfs/LICENSE.txt")) { rename { "PhysFS-LICENSE.txt" } }
    from(repoRoot.resolve("third_party/libADLMIDI/LICENSE")) { rename { "libADLMIDI-LICENSE.txt" } }
    from(repoRoot.resolve("third_party/libADLMIDI/LICENSE.GPL-3.txt")) { rename { "libADLMIDI-LICENSE.GPL-3.txt" } }
    from(repoRoot.resolve("third_party/libADLMIDI/LICENSE.LGPL-2.1.txt")) { rename { "libADLMIDI-LICENSE.LGPL-2.1.txt" } }
}
tasks.named("preBuild") { dependsOn(copyLicenses) }

/* the one place for the app version: versionName and the engine (main menu, log) */
val d2dsVersion = "1.1.0"

android {
    namespace = "io.github.sergeshack.descent2ds"
    compileSdk = 37
    buildToolsVersion = "36.0.0"
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "io.github.sergeshack.descent2ds"
        minSdk = 26
        targetSdk = 34
        versionCode = 110
        versionName = d2dsVersion
        ndk { abiFilters += listOf("arm64-v8a") }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DANDROID_STL=c++_shared")
                // engine flags are set in CMakeLists.txt; Release keeps -O2 sane in debug APKs too
                arguments += listOf("-DCMAKE_BUILD_TYPE=Release")
                // the app version, shown by the engine in the main menu
                arguments += listOf("-DD2DS_VERSION=$d2dsVersion")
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
            assets.srcDir(licenseAssets)
        }
    }

    /* Release signing from the environment (local.env, sourced by env.sh):
     * RELEASE_KEYSTORE, RELEASE_KEY_ALIAS, RELEASE_KEYSTORE_PASSWORD and
     * optionally RELEASE_KEY_PASSWORD (default: the store password). The
     * D2DS_KEYSTORE / D2DS_KEY_ALIAS / D2DS_KEYSTORE_PASSWORD / D2DS_KEY_PASSWORD
     * names work too. build-app.sh refuses a release build without them. */
    fun env(vararg names: String) = names.firstNotNullOfOrNull { System.getenv(it)?.takeIf(String::isNotEmpty) }
    /* or RELEASE_KEYSTORE_PROPERTIES: a properties file with storeFile,
     * storePassword, keyAlias, keyPassword (kept next to the keystore) */
    val keyProps = Properties()
    env("RELEASE_KEYSTORE_PROPERTIES")?.let { p -> file(p).inputStream().use { keyProps.load(it) } }
    fun prop(name: String) = keyProps.getProperty(name)?.takeIf(String::isNotEmpty)
    val keystore = prop("storeFile") ?: env("RELEASE_KEYSTORE", "D2DS_KEYSTORE")
    if (keystore != null) {
        val storePass = prop("storePassword") ?: env("RELEASE_KEYSTORE_PASSWORD", "D2DS_KEYSTORE_PASSWORD")
        signingConfigs {
            create("release") {
                storeFile = file(keystore)
                storePassword = storePass
                keyAlias = prop("keyAlias") ?: env("RELEASE_KEY_ALIAS", "D2DS_KEY_ALIAS")
                keyPassword = prop("keyPassword") ?: env("RELEASE_KEY_PASSWORD", "D2DS_KEY_PASSWORD") ?: storePass
            }
        }
        buildTypes {
            getByName("release") {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    packaging { jniLibs { useLegacyPackaging = false } }

    lint { abortOnError = false; checkReleaseBuilds = false }
}
