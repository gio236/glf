CC = gcc
DEST = nglf.c
TARGET = glf

all: comp

comp:
		$(CC) $(DEST) -o $(TARGET) && ./$(TARGET)
