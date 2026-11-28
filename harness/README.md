# Debugger Wire Harness

The initial firmware flash of the Logitech M240 Bluetooth Mouse requires attaching to the Mouse's GND, VCC_MCU, SWDIO, SWCLK pins on the underside of the logic board. The Debugger Wire Harness fits in the mouse board's mouse wheel cutout to help easily align 4 dupont jumper wires to the pins.

There is an [STL file](./Debugger%20Wire%20Harness.stl) for quickly printing the harness, and a [STEP model](./Debugger%20Wire%20Harness.step), for further customization.

Once the board is out of the mouse case, remove the scroll wheel, and locate the pins on the underside of the mouse board. Highlighted in red in the image below.

<div align="center"><img src="pins.png" alt="SWDIO pins" style="vertical-align: middle; padding: 10px; width: 300px"></div>

The pin names all appear below the actual pin pads which are labeled with Test Point (TP) designators.

| Pin name | Pin Designator |
| -------- | -------------- |
| GND      | TP4            |
| VCC_MCU  | TP1            |
| SWDIO    | TP2            |
| SWCLK    | TP3            |

It is recommended to gently scuff the pin pads as they tend to be covered with mask material which prevents electrical contact.

Insert four male Dupont jumper wires into their positions in the harness from the flat side of the harness. Ensure the pins poke out to the other side of the harness block. Insert the harness alignment block into the PCB scroll wheel cutout, ensuring that the pins align with and press against the contact pads on the board. If the pins don't quite align, it is easy to bend the wire pins a bit and try again.

The final result should look like this:

<div align="center"><img src="harness.png" alt="Wired Harness" style="vertical-align: middle; padding: 10px; width: 300px"></div>
