#include "Mase/Mase.h"
#include "Context/Context.h"

void Mase::run() {
  Init();

  while (!mase::Context::GetInstance().GetWindowShouldClose()) {
    Render();
    mase::Context::GetInstance().Update();
  }

  Shutdown();
}

void Mase::Init() {
  mase::Context::GetInstance().Init();
  auto &renderer = mase::Context::GetInstance().m_renderer;

  model = renderer.LoadMMDModel(
      "/home/fxian39/mase/Assets/models/REM's SEKAI Style Hatsune Miku VS - "
      "ver.1.3/REM式プロセカ風初音ミクVS.pmx",
      "/home/fxian39/mase/Assets/mmd/");
}

void Mase::Shutdown() { mase::Context::GetInstance().Shutdown(); }

void Mase::Render() {
  auto &renderer = mase::Context::GetInstance().m_renderer;

  if (!renderer.begin())
    return;
  {
    renderer.DrawMMDModel(model);
  }
  renderer.end();
}
