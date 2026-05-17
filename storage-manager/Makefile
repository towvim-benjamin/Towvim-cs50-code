CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -D_XOPEN_SOURCE=700
TARGET  = storage

$(TARGET): storage.c
	$(CC) $(CFLAGS) -o $(TARGET) storage.c

clean:
	rm -f $(TARGET)
