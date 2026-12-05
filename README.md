# PROJECT NOTE

This _was_ a project in the works, however, considering no work had been done in a while (plus I'm not really interested in HP2 Seattle anymore), I'm publishing this as-is.

It is very broken and needs a lot of work. Use at your own risk (**this is your loud noise warning**).

# Jinzo for NFS Hot Pursuit 2

This is a plugin for Need for Speed Hot Pursuit 2 which replaces the stock engine sounds with Ginsu based sounds.

It integrates the [BASSGinsu](https://github.com/xan1242/BASSGinsu) library closely into the game for improved engine sound playback.

The integration is low-level, so the native effects and 3D sound from the game are kept intact.

## Configuration & setup

In the `audio/ginsu` directory, simply create an .ini file matching the car's name (from the `Cars` directory, e.g. `modenas` for 360 Spider). 

Use `example.ini` as a basis and check it out for more detailed information about the available parameters.



In case a configuration file is missing or is invalid in some way, it should not replace the stock sound.

## Known issues / limitations

- Opponent cars don't get affected - they're handled separately

- Pausing/unpausing can cause the right channel to crackle - buffering issues

- RPM changes are low-res in the game code and are not very smooth

- Shifting sounds are completely absent in the game

- Game's simulation isn't very accurate to begin with (e.g. wheels spinning at less than half the RPM range, you don't hear the rev limiter at all)

- Decel gins sound a bit scuffed (BASSGinsu issue)

- Transmission whine speed response is jittery (BASSGinsu issue)

## TODO

- Maybe implement a similar system to ABK with high/low pitch-bend samples
