#ifndef MASE_H
#define MASE_H

#include <Renderer/Renderer.h>

class Mase {
public:
  static Mase &GetInstance() {
    static Mase mase;
    return mase;
  }

  void run();

private:
  mase::Model model;

  void Init();
  void Render();
  void Shutdown();
};

#endif // !MASE_H
