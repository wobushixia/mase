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
      "../Assets/models/どっと式初音ミクV3ver.2.00/どっと式初音ミク_V3.pmx");
}

void Mase::Shutdown() { mase::Context::GetInstance().Shutdown(); }

void Mase::Render() {
  auto &renderer = mase::Context::GetInstance().m_renderer;

  if (!renderer.begin())
    return;
  {
    renderer.DrawMesh(model);
  }
  renderer.end();
}
