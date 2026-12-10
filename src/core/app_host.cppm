//
// Created by love-yuri on 2026/12/10.
//

export module yuri.core:app_host;

export struct AppHost {
  virtual ~AppHost() = default;
  virtual void register_window(void * window) = 0;
};
