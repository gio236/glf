#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <dirent.h>

struct termios orig_termios;
char path[256] = ".";
int ind = 0;

struct fileattr
{
  unsigned char d_type; /* Type of file; not supported */
  char d_name[256]; /* Null-terminated filename */
};

void disableRawMode(void)
{
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enableRawMode(void) 
{
  tcgetattr(STDIN_FILENO, &orig_termios);
  atexit(disableRawMode);
  struct termios raw = orig_termios; 
  // Disabilita flag di input (Ctrl-S/Q, traduzione CR in NL, ecc.)
  raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON); 
  // Disabilita post-processing dell'output (es. traduzione \n in \r\n)
  raw.c_oflag &= ~(OPOST); 
  // Imposta caratteri a 8 bit
  raw.c_cflag |= (CS8); 
  // Disabilita eco, modalità canonica (lettura riga per riga), segnali (Ctrl-C/Z) e Ctrl-V
  raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);

  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}

int loadDir(struct fileattr** list, int *len, char path[])
{
  // declare dirs and dirp and check for errors
  DIR* dirp = opendir(path);
  if(dirp == NULL)
  {
    perror("opendir");
    return -1;
  }
  struct dirent* dirs;

  // see how many file/dir are in the path
  *len = 0;
  while((dirs = readdir(dirp)) != NULL) (*len)++;
  struct fileattr* tmp = realloc(*list, (*len) * sizeof(struct fileattr));
  if(!tmp)
  {
    perror("malloc");
    return -1;
  }

  *list = tmp;

  rewinddir(dirp); // riscala l'indice interno a 0 cosi da riscorrere la dir

  int i = 0;
  // print them and assing them all to list[]
  while((dirs = readdir(dirp)) != NULL)
  {
    (*list)[i].d_type = dirs->d_type;
    strcpy((*list)[i].d_name, dirs->d_name);
    i++;
  }

  closedir(dirp);

  return 0;
}

void printDir(struct fileattr **list, int *len)
{
  for(int i = 0; i < *len; i++)
  {
    if((*list)[i].d_type == DT_DIR) printf("* %s\r\n", (*list)[i].d_name);
    else printf("%s\r\n", (*list)[i].d_name);
  }
}

int main(int argc, char* argv[])
{
  enableRawMode();
  setvbuf(stdout, NULL, _IONBF, 0);

  if(argc > 1) strcpy(path, argv[1]);

  int len = 0;
  struct fileattr* list = malloc(len * sizeof(struct fileattr));
  if(!list)
  {
    perror("malloc");
    return -1;
  }

  loadDir(&list, &len, path);
  printDir(&list, &len);

  printf("\r\n");

  char ch;
  while(read(STDIN_FILENO, &ch, 1) >= 0 && ch != 'q')
  {
    if(ch == 'j' && ind < len - 1) { ind++; }
    if(ch == 'k' && ind > 0) { ind--; }

    printf("\r\033[2K");
    printf("%s", list[ind].d_name);
  }

  //printf("%s\r\n", list[ind]->d_name);

  free(list);
  return 0;
}
