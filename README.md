PMW3610 driver implementation for ZMK with at least Zephyr 3.5

This work is based on [ufan's implementation](https://github.com/ufan/zmk/tree/support-trackpad) of the driver.

## Installation

Only GitHub actions builds are covered here. Local builds are different for each user, therefore it's not possible to cover all cases.

Include this project on your ZMK's west manifest in `config/west.yml`:

```yml
manifest:
  remotes:
    - name: zmkfirmware
      url-base: https://github.com/petejohanson
    - name: inorichi
      url-base: https://github.com/inorichi
  projects:
    - name: zmk
      remote: zmkfirmware
      revision: feat/pointers-move-scroll
      import: app/west.yml
    - name: zmk-pmw3610-driver
      remote: inorichi
      revision: main
  self:
    path: config
```

Then, edit your `build.yml` to look like this, 3.5 is now on main:

```yml
on: [workflow_dispatch]

jobs:
  build:
    uses: zmkfirmware/zmk/.github/workflows/build-user-config.yml@main
```

Now, update your `board.overlay` adding the necessary bits (update the pins for your board accordingly):

```dts
&pinctrl {
    spi0_default: spi0_default {
        group1 {
            psels = <NRF_PSEL(SPIM_SCK, 0, 8)>,
                <NRF_PSEL(SPIM_MOSI, 0, 17)>,
                <NRF_PSEL(SPIM_MISO, 0, 17)>;
        };
    };

    spi0_sleep: spi0_sleep {
        group1 {
            psels = <NRF_PSEL(SPIM_SCK, 0, 8)>,
                <NRF_PSEL(SPIM_MOSI, 0, 17)>,
                <NRF_PSEL(SPIM_MISO, 0, 17)>;
            low-power-enable;
        };
    };
};

&spi0 {
    status = "okay";
    compatible = "nordic,nrf-spim";
    pinctrl-0 = <&spi0_default>;
    pinctrl-1 = <&spi0_sleep>;
    pinctrl-names = "default", "sleep";
    cs-gpios = <&gpio0 20 GPIO_ACTIVE_LOW>;

    trackball: trackball@0 {
        status = "okay";
        compatible = "pixart,pmw3610";
        reg = <0>;
        spi-max-frequency = <2000000>;
        irq-gpios = <&gpio0 6 (GPIO_ACTIVE_LOW | GPIO_PULL_UP)>;

        /*   optional features   */
        // snipe-layers = <1>;
        // scroll-layers = <2 3>;
        // automouse-layer = <4>;

        /*   optional: ball action on specific layers  */
        // arrows {
        //     layers = <3>;
        //     bindings =
        //         <&kp RIGHT_ARROW>,
        //         <&kp LEFT_ARROW>,
        //         <&kp UP_ARROW>,
        //         <&kp DOWN_ARROW>;
        //
        //     /*   optional: ball action configuration  */
        //     tick = <10>;
        //     // wait-ms = <5>;
        //     // tap-ms = <5>;
        // };
    };
};

/ {
  trackball_listener {
    compatible = "zmk,input-listener";
    device = <&trackball>;

  };
};
```

Now enable the driver config in your `board.config` file (read the Kconfig file to find out all possible options):

```conf
CONFIG_SPI=y
CONFIG_INPUT=y
CONFIG_ZMK_MOUSE=y
CONFIG_PMW3610=y
```

## Runtime tuning

`CONFIG_PMW3610_RUNTIME_TUNING=y` turns CPI, CPI dividor, automouse timeout,
movement threshold and scroll tick into runtime values. The Kconfig options
become the power-on defaults; the snipe values stay compile-time.

Add the behavior to your keymap and bind it with the action number as its
parameter:

```dts
/ {
    behaviors {
        tune: tune {
            compatible = "zmk,behavior-pmw3610-tune";
            display-name = "Trackball Tuning";
            #binding-cells = <1>;
        };
    };
};
```

| param1 | Action                    | Step   | Range     |
| ------ | ------------------------- | ------ | --------- |
| 0 / 1  | CPI up / down             | 200    | 200..3200 |
| 2 / 3  | CPI dividor up / down     | 1      | 1..8      |
| 4 / 5  | Automouse timeout up/down | 50 ms  | 100..1500 |
| 6 / 7  | Movement threshold up/dn  | 1      | 0..30     |
| 8 / 9  | Scroll tick up / down     | 4      | 4..128    |
| 10     | Save to settings          |        |           |
| 11     | Reset to Kconfig defaults |        |           |
| 12     | Type the current values   |        |           |

CPI steps by 200 because the sensor's resolution register is expressed in units
of 200 cpi.

Changes take effect immediately but are volatile until action 10 writes them to
the `pmw3610/tune` settings key; nothing is saved automatically. Action 12 makes
the keyboard type its own state, for example `CPI1600 D4 =400 TO500 TH0 ST32 [S]`
(`=400` is the effective resolution, CPI divided by the dividor),
where `[S]` means the values are on flash and `[U]` means they are not. The
typeout assumes a US layout on the host.
