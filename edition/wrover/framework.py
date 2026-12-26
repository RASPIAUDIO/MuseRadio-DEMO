Import("env")

from os.path import join
packages = env.subst("$PROJECT_PACKAGES_DIR")
arduino = join(packages, "framework-arduinoespressif32", "libraries")
idf = join(packages, "framework-espidf", "components")
codec = join(env.subst("$PROJECT_DIR"), "managed_components", "espressif__esp_audio_codec", "include")
env.Append(CPPPATH=[
    codec, join(codec, "decoder"),
    arduino,
    *(join(arduino, name, "src") for name in ("Network", "FS", "HTTPClient")),
    *(join(idf, name, "include") for name in ("esp_event", "esp_netif", "esp_timer", "pthread")),
    join(idf, "mbedtls", "port", "include"), join(idf, "mbedtls", "mbedtls", "include"),
    join(env.subst("$PROJECT_DIR"), "managed_components", "espressif__mdns", "include")
])
