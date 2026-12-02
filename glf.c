#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <dirent.h>

struct termios orig_termios;
char path[] = ".";

void disableRawMode(void) 
{
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enableRawMode(void) 
{
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(disableRawMode);
    struct termios raw = orig_termios; // Disabilita flag di input (Ctrl-S/Q, traduzione CR in NL, ecc.)
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON); // Disabilita post-processing dell'output (es. traduzione \n in \r\n)
    raw.c_oflag &= ~(OPOST); // Imposta caratteri a 8 bit
    raw.c_cflag |= (CS8); // Disabilita eco, modalità canonica (lettura riga per riga), segnali (Ctrl-C/Z) e Ctrl-V
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG); // Timeout per read(): ritorna subito se non ci sono byte (opzionale)
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}


int main(int argc, char* argv[])
{
  enableRawMode();

  if(argc > 1) strcpy(path, argv[1]);

  // declare dirs and dirp and check for error
  DIR* dirp = opendir(path);
  if(dirp == NULL) return -1;
  struct dirent* dirs;

  // see how many file/dir are in the path
  int len = 0;
  while((dirs = readdir(dirp)) != NULL) len++;
  DIR* list[len];
  dirp = opendir(path);

  // print them
  while((dirs = readdir(dirp)) != NULL)
  {
    if(dirs->d_type == DT_DIR) printf("* %s\r\n", dirs->d_name);
    else printf("%s\r\n", dirs->d_name);
  }

  closedir(dirp);

  char ch;
  while(read(STDIN_FILENO, &ch, 1) >= 0 && ch != 'q')
  {
  }

  return 0;
}
