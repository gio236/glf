CC = gcc
DEST = nglf.c
TARGET = glf

FLAG = -Wall -Wextra -Wpedantic -Werror

all: comp

comp:
		$(CC) $(DEST) $(FLAG) -o $(TARGET) && ./$(TARGET)
