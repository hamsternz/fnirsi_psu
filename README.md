# fnirsi_psu
Simple CLI tool for the FNIRSI IPS3608 power supply.

This is not supposed to be fully featured, just a scripting utility.

Build
-----
If you have a C compiler installed, Just run 'make'.

Usaage
------
Has four simple commands:

    $ fnirsi_psu /dev/ttyACM0 set 5.0 1.0    # Set to 5V 1A
    $ fnirsi_psu /dev/ttyACM0 on             # Enable the output
    $ fnirsi_psu /dev/ttyACM0 status         # Show V, A and W
    $ fnirsi_psu /dev/ttyACM0 off            # Disable the output

NOTE:
-----
This program works for me, I suggest you test it without your 
load attached first, just in case it doesn't work as expected for you.
