/**********************************************************
 * fnirsi_psu,c : A simple control for the FNIRSI IPS3605
 *
 * (c) 2026 Mike Field - hamster@snap.net.nz
 *
 * Intended for a simple scripting interface, just to 
 * turn the PSU off and on, and log the output levels:
 *
 *     $ ./fnirsi_psu status /dev/ttyACM0
 *      0.000 V,   0.000 A,  0.000 W
 *     $ ./fnirsi_psu on /dev/ttyACM0
 *     Power supply turned on
 *     $ ./fnirsi_psu status /dev/ttyACM0
 *      3.160 V,   0.317 A,  1.000 W
 *     $ ./fnirsi_psu off /dev/ttyACM0
 *     Power supply turned off
 * 
 *
 * Based on information from 'newfnrs' by alexgavs 
 * (https://github.com/alexgavs/newfnrs), a python library
 * for full control of hhe power supply.
 *
 *********************************************************/
#include <stdio.h>
#include <unistd.h>
#include <termios.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

unsigned char str_connect[]    = {0xF1, 0xC1, 0x00, 0x01, 0x01, 0x02};
unsigned char str_on[]         = {0xF1, 0xB1, 0xDB, 0x01, 0x01, 0xDD};
unsigned char str_off[]        = {0xF1, 0xB1, 0xDB, 0x01, 0x00, 0xDC};
unsigned char str_disconnect[] = {0xF1, 0xC1, 0x00, 0x01, 0x00, 0x01};

void switch_to_raw(int fd) {
    struct termios raw;
    if (tcgetattr(fd,&raw) < 0) {
       fprintf(stderr, "WARNING: Unable to switch to raw mode");
    }
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 5; raw.c_cc[VTIME] = 8; /* after 5 bytes or .8 seconds
                                                after first byte seen      */
    raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0; /* immediate - anything       */
    raw.c_cc[VMIN] = 2; raw.c_cc[VTIME] = 0; /* after two bytes, no timer  */
    raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 8; /* after a byte or .8 seconds */

    if (tcsetattr(fd,TCSAFLUSH,&raw) < 0) {
        fprintf(stderr, "WARNING: Unable to switch to raw mode");
    }
}
 
int process_status_frame(unsigned char *buf, int len) {
  int chksum = 0;

  if(len < 17) {
    //printf("Too short\n");
     return 0;
  }

  if(buf[0] != 0xF0 || buf[1] != 0xA1 || buf[2] != 0xc3) {  
    // Not live data frame
    return 0;
  }

  for(int i = 2; i < len-1; i++ ) {
    chksum += buf[i];
  }
  chksum &= 0xFF;

  if(chksum != buf[len-1]) {
    printf("Checksum failed - %02x %02x\n", chksum, (chksum-buf[len-1])&0xFF);
    return 0;
  }

  printf("%6.3f V,  %6.3f A, %6.3f W\n",*(float *)(buf+4), *(float *)(buf+8), *(float *)(buf+12));
  return 1;
}


void read_status(int fd) {
    int i = 0;
    unsigned char buffer[128];
    while(1) {
	if(i > sizeof(buffer)) {
	   goto err;
	}
        if(read(fd, buffer+i,1)!=1) {
	   goto err;
	}
	i++;
	switch(i) {
	    case 1:  if(buffer[0] != 0xF0) i = 0; break;
	    case 2:  if(buffer[1] != 0xA1) i = 0; break;
	    case 3:  if(buffer[2] != 0xC3) i = 0; break;
	    case 4:  if(buffer[3] != 0x0C) i = 0; break;
	    case 17: if(process_status_frame(buffer, i)) return; 
		     i = 0; 
		     break;
	    default: break;
	}
    }
err:
    printf("Error reading device\n");
}

unsigned char checksum(unsigned char *b, int len) {
   unsigned char c = 0;
   for(int i = 2; i < len; i++)
        c+= b[i];
   return c;
}

void set_output_power(int fd, float v, float a) {
    unsigned char msg[14];
    msg[0] = 0xF1;  // Req Set
    msg[1] = 0xB1;  // Write Byte 
    msg[2] = 0xC1;  // Set Voltage
    msg[3] = 0x04;  // Length
    memcpy(msg+4,&v,sizeof(v));
    msg[8] = checksum(msg, 8);
    if(write(fd, msg, 9)!=9) {
       perror("Write error");
    }

    msg[2] = 0xC2;  // Set Current
    memcpy(msg+4,&a,sizeof(a));
    msg[8] = checksum(msg, 8);
    if(write(fd, msg, 9)!=9) {
       perror("Write error");
    }
}

int main(int argc, char *argv[]) {
    int power_on   = 0;
    int power_off  = 0;
    int show_status = 0;
    int set_output = 0;
    float value_v = 0.0; 
    float value_a = 0.0;

    alarm(5); // Time out after 5 seconds

    if(argc < 3) {
       goto usage;
    }

    if(argc == 3 && strcmp(argv[2],"on")==0) {
        power_on = 1;
    } else if(argc == 3 && strcmp(argv[2],"off")==0) {
        power_off = 1;
    } else if(argc == 3 && strcmp(argv[2],"status")==0) {
        show_status = 1;
    } else if(argc == 5 && strcmp(argv[2],"set")==0) {
        set_output = 1;
	if(sscanf(argv[3], "%f", &value_v)!= 1)
	    goto range_error;
	if(sscanf(argv[4], "%f", &value_a)!= 1)
	    goto range_error;
	if(value_v <= 0.001 || value_v > 36.0)
	    goto range_error;
	if(value_a <= 0.001 || value_a > 8.00)
	    goto range_error;
    } else {
        goto usage;
    }

    int fd = open(argv[1],O_RDWR);
    if(fd < 0) {
	printf("ERROR: Unable to open '%s'.\n",argv[1]);
	return 0;
    }
 
    switch_to_raw(fd);

    // Connect to the PSU
    if(write(fd, str_connect, 6)!=6) goto write_error;
    usleep(100000);

    // Take the requested action
    if(power_on) {
        if(write(fd, str_on, 6)!=6) goto write_error;
	printf("Power supply turned on\n");
    }

    if(power_off) {
        if(write(fd, str_off, 6)!=6) goto write_error;
	printf("Power supply turned off\n");
    }

    if(show_status) {
        read_status(fd);	
    }

    if(set_output) {
       set_output_power(fd, value_v, value_a);	
    }

    // Disconnect from PSUn
    usleep(100000);
    if(write(fd, str_disconnect, 6)!=6) goto write_error;

    close(fd);
    return 0;


usage:
    printf("%s: device on|off|status|set [ value_v value_a ]\n", argv[0]);
    return 0;
range_error:
    printf("ERROR: Value out of range\n");
    return 0;
write_error:
    perror("Write error");
    close(fd);
    return 0;
}
