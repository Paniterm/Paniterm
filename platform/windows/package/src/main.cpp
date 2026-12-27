#include <windows.h>

import huxerui.windows.installer;
import paniterm.setup;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t*, int) {
  return huxerui::windows::RunInstallerApplication();
}
