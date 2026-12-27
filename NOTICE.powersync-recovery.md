# Optional PowerSync recovery adapter

`components/tesla_ble_vehicle/powersync_recovery.cpp` and
`powersync_recovery_policy.h` are AGPL-3.0-only and derive from PowerSync's
producer-owned recovery component. The existing source and licence notices
remain applicable to the other component files. The TeslaBLE library is also
AGPL-3.0-only.

The adapter is enabled only when `recovery_proof` is configured. It requires a
matching TeslaBLE revision exposing correlated native charge reports. Existing
configurations without the optional recovery field retain their original
control behaviour and remain compatible with the existing library API.

Pair the bridge before enabling `recovery_proof` for inventory recovery. With
the adapter enabled, missing or unreadable recovery storage starts the bridge
in a control hold. This includes the first opt-in boot and a boot after ESPHome
erases NVS. Recovery stays held if the original pairing or affected inventory
cannot be established.

Recovery records current-state convergence; it does not reconstruct an old
command outcome or claim a vehicle queue-drain guarantee. The operator must
use the complete PowerSync inventory transaction to release a held bridge.

While held after a recovery reboot, the bridge polls the car's charge state and
may wake it. Polling stops five minutes after boot if nothing was released; the
control hold stays. A new recovery request, or `read:` with the same nonce,
starts another five-minute window, as does a reboot.
