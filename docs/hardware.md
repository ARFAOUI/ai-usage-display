# Hardware

Seeed Studio SenseCAP Indicator (D1 series).

| Part | Detail |
|---|---|
| Screen | 4 inch, 480 x 480, capacitive touch |
| Main chip | ESP32-S3, 8 MB flash, PSRAM, 2.4 GHz WiFi. Runs this firmware |
| Second chip | RP2040. Not used and not changed |
| USB | One cable, two ports. ESP32-S3: `/dev/cu.usbserial-*`, RP2040: `/dev/cu.usbmodem*` (macOS names) |

## Messages in laptop mode

One line of JSON each, 115200 baud. The screen asks when it starts, every `REFRESH_MINUTES`, and every 10 seconds while there is no answer:

```json
{"cmd":"refresh"}
```

The laptop answers. `left` is in percent, `resets_in` in seconds:

```json
{"plans":{"glm":{"state":"ok","left":9,"resets_in":3120},"claude":{"state":"login"}}}
```

`state` is `ok`, `login` (login ran out) or `error`. A plan that is not listed is hidden.
