CC ?= gcc
CFLAGS = -Iinclude -lpthread -Wall -Werror
SRC = aesdsocket.c
OBJECTS=$(wildcard *.o)
TARGET = aesdsocket
CROSS_COMPILE: $(SRC)
	$(CROSS_COMPILE)$(CC) -o $(TARGET) $(CFLAGS) $(SRC) $(LDFLAGS)
default:
	$(CC) -o $(TARGET) $(SRC) $(CFLAGS) 
clean:
	rm -f $(TARGET) $(OBJECTS) 
