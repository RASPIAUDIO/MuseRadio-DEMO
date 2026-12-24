# Embedded Sendspin server for Muse Radio

This directory contains a source subset of [Sendspin/sendspin-server-cpp at c33d6e5](https://github.com/Sendspin/sendspin-server-cpp/tree/c33d6e579ed620b5d187a6bda52897897e6fa638). Keep LICENSE and NOTICES.md with the sources. The existing Sendspin player remains in the separate sendspin_lib component.

## Local changes to carry over on upgrades

- Reuse the ESP-IDF dependencies already present in the Muse build, including the Noise implementation. Preserve the existing player and its formats.
- Allow an outbound connection without opening a listening socket when the server port is zero. MuseGroup disables browsing and advertising and dials one specific player.
- Limit the embedded profile, staging buffers and connection budget to one group and one player. Keep internal memory in reserve.
- Use stereo signed 16-bit PCM at the input rate. Decline rate conversion and server-side artwork. Exclude the large resampling, image and compression paths from the linked app.
- Check the 5 MiB partition and run the [two-radio lab](../../../../recovery/B56.md) on any upgrade. Monitor absolute I2S lag as well as protocol status.

MuseGroup.cpp in RadioV01 owns the server lifetime, persistence, approval, I2S delay and clock tracking. The server and its working buffers exist only during a requested session.
