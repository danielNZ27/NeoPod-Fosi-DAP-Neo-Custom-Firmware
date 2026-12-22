# NeoPod v1.8.4: rebased on Fosi stock V1.62

Firmware: **DP3_V184.IMG** for the Fosi Audio DAP Neo.

The image is now built on Fosi's V1.62 firmware instead of V1.37. NeoPod's features
are the same as v1.8.3. **This build has not been tested on hardware yet.**

NeoPod replaces the stock main program, so stock V1.62's own fixes do not carry over.

## Install

Extract the complete ZIP into one folder. Set the player to USB Storage mode,
power off, then hold **Vol+ + Vol- + OK** while reconnecting USB. Release after
3-5 seconds; the screen stays black.

Open **flash-neo.exe**, choose **DP3_V184.IMG**, and follow the three pages, or run:

```powershell
python flash-neo.py DP3_V184.IMG
```

Both tools validate the image and all six SD companions and flash both slots. Keep USB
connected. If reset stalls, press the pinhole reset once while the helper waits.
The version shown on the player should read **NeoPod v1.8.4**.

## Going back

Flash `DP3_V183.IMG` from the v1.8.3 package the same way, or flash Fosi's stock image
with `python flash-neo.py DP3_V162.IMG --skip-companions`. NeoPod v1.6.2 also used the
file name `DP3_V162.IMG`; use the file from Fosi's download to return to stock.
