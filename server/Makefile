CC = gcc
CFLAGS = -Iinclude -lpthread -Wall --no-warnings
SRC = $(wildcard *.c)

OBJECTS=$(wildcard *.o)
TARGET = aesdsocket
CROSS_COMPILE: $(SRC)
	$(CROSS_COMPILE)$(CC) -o $(TARGET) $(CFLAGS) $(SRC)
default:
	$(CC) -o $(TARGET) $(SRC) $(CFLAGS) 
clean:
	rm -f $(TARGET) $(OBJECTS) 
