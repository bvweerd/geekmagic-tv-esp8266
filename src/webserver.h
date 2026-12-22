#ifndef WEBSERVER_H
#define WEBSERVER_H

#include "display.h"

extern int currentBrightness;
extern int currentTheme;
extern char currentImage[DISPLAY_PATH_BUFFER_SIZE];

void webserverInit();
void webserverHandle();

#endif
