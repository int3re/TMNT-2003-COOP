// No game data required. Also runnable beside either local TMNT.DAT:
// game_text_test.exe <auto|en|ru> <expected language>.
#include "mod/game_text.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace {
bool visible(const game_text::Bitmap& b) {
  return b.w > 0 && b.h > 0 && b.text_w > 0 && b.text_w <= b.w &&
         b.bgra.size() == size_t(b.w) * b.h &&
         std::any_of(b.bgra.begin(), b.bgra.end(), [](uint32_t p) { return (p >> 24) > 160; });
}
}  // namespace

int main(int argc, char** argv) {
  using namespace game_text;
  if (argc != 3) return 2;
  configure(argv[1]);
  if (std::string(tr("ru", "en")) != argv[2] || !load()) return 3;
  Bitmap b;
  if (!compose(tr("СЕТЕВАЯ ИГРА", "NETWORK"), b, 4, Style::MainMenu) || !visible(b)) return 4;
  if (!compose(tr("ЧЕТЫРЕ ИГРОКА", "4 PLAYERS"), b, 16, Style::Story) || !visible(b)) return 5;
  if (!compose("ABC 123", b) || !visible(b)) return 6;
  if (!plain("Raph_77", b) || !visible(b) || !plain("Донни", b) || !visible(b)) return 7;
  if (plain(std::string(1025, 'a'), b) || compose(std::string(1025, 'a'), b)) return 8;
  std::printf("PASS: %s -> %s\n", argv[1], argv[2]);
  return 0;
}
