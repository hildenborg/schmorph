SCHMORPH
========

A game for the Atari STE. Fly over small polygon planets, fetch the yellow
pods, shoot what is in the way, and leave through the portal when you have
enough pods.

Needs an STE, Mega STE, Mega ST (a blitter) or Falcon, a colour monitor and
512 KB. The Falcon has only been tried in an emulator.
A Mega ST has no DMA sound: the drums and explosions are simpler there.


The files
---------

SCHMORPH.PRG   The game. Start it from the desktop.
SCHROUTE.PRG   A benchmark. You only need it to measure speed.


Playing (SCHMORPH.PRG)
----------------------

               Keyboard             Joystick, port 1    Jaguar pad, port A
Steer          arrows               stick               pad
Fire           Space                button              B
Faster         left Shift or A                          A
Slower         Control or Z                             C
Smart bomb     Alternate or B                           Option
Pause          P                                        Pause
Swap up/down   I
Give up        Esc (on the title: back to the desktop)

Pushing the stick forward dives. The speed stays where you leave it.

On the scanner at the right, pods are yellow, enemies red, vaults grey and
the portal white. The dark lines are mountains, too high to fly over: look
for the gaps. When the portal is open, an arrow shows the way to it.

- Vaults, the grey towers, have a pod in them: shoot them open.
- Snatchers, green, carry pods away: shoot them and the pod falls.
- Towers send out fighters until you shoot the top off.
- Boxes: green repairs the shields, yellow is another gun, red a bomb.


The benchmark (SCHROUTE.PRG)
----------------------------

Start it and wait. The ship flies by itself along a fixed route for 30
seconds. Then it shows how many frames were drawn, for example

   00132 frames in 01510 VBLs at 50 Hz:
   04.37 a second

and waits for a key. More frames is faster. The flight is the same at any
speed, so machines can be compared. The route is a hard one: the game is
mostly faster than this. The example is from an emulated 8 MHz STE.
