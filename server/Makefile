CC ?= gcc
CHAR_DRIVER=USE_AESD_CHAR_DEVICE
CFLAGS = -Iinclude -lpthread -Wall -Werror
SRC = aesdsocket.c
OBJECTS=$(wildcard *.o)
TARGET = aesdsocket
CHAR_DRIVER: $(SRC) $(CROSS_COMPILE)
	$(CROSS_COMPILE)$(CC) -o $(TARGET) $(CFLAGS) $(SRC) $(LDFLAGS) -D$(CHAR_DRIVER)=1
CROSS_COMPILE: $(SRC)
	$(CROSS_COMPILE)$(CC) -o $(TARGET) $(CFLAGS) $(SRC) $(LDFLAGS) 
default:
	$(CC) -o $(TARGET) $(SRC) $(CFLAGS) 
clean:
	rm -f $(TARGET) $(OBJECTS) 
