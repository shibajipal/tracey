#include"default_scene.h"

#include<SDL.h>
#include"imgui.h"
#include"imgui_impl_sdl2.h"
#include"imgui_impl_sdlrenderer2.h"

#include<algorithm>
#include<chrono>
#include<cmath>
#include<cstdint>
#include<iostream>
#include<vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

double deg_to_rad(double deg) {
  return deg * kPi / 180.0;
}

double rad_to_deg(double rad) {
  return rad * 180.0 / kPi;
}

vec3 forward_from_angles(double yaw_deg, double pitch_deg) {
  double yaw = deg_to_rad(yaw_deg);
  double pitch = deg_to_rad(pitch_deg);
  double cp = std::cos(pitch);
  return unit_vector(vec3(cp * std::cos(yaw), std::sin(pitch), cp * std::sin(yaw)));
}

void angles_from_forward(const vec3& dir, double& yaw_deg, double& pitch_deg) {
  vec3 f = unit_vector(dir);
  double clamped_y = std::clamp(f.y(), -1.0, 1.0);
  pitch_deg = rad_to_deg(std::asin(clamped_y));
  yaw_deg = rad_to_deg(std::atan2(f.z(), f.x()));
}

SDL_Rect compute_fit_rect(int win_w, int win_h, int img_w, int img_h) {
  if (img_w <= 0 || img_h <= 0 || win_w <= 0 || win_h <= 0) {
    return SDL_Rect{0, 0, win_w, win_h};
  }
  double scale = std::min(double(win_w) / img_w, double(win_h) / img_h);
  int dst_w = static_cast<int>(img_w * scale);
  int dst_h = static_cast<int>(img_h * scale);
  int dst_x = (win_w - dst_w) / 2;
  int dst_y = (win_h - dst_h) / 2;
  return SDL_Rect{dst_x, dst_y, dst_w, dst_h};
}

bool upload_frame(
    SDL_Renderer* renderer,
    SDL_Texture*& texture,
    int& tex_w,
    int& tex_h,
    const std::vector<std::uint8_t>& pixels,
    int img_w,
    int img_h) {
  if (!texture || tex_w != img_w || tex_h != img_h) {
    if (texture) {
      SDL_DestroyTexture(texture);
      texture = nullptr;
    }
    texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,
        img_w,
        img_h);
    if (!texture) {
      return false;
    }
    SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest);
    tex_w = img_w;
    tex_h = img_h;
  }
  SDL_UpdateTexture(texture, nullptr, pixels.data(), img_w * 4);
  return true;
}

double auto_focus_distance(
    const hittable_list& world,
    const point3& origin,
    const vec3& forward,
    double fallback_dist) {
  hit_record rec;
  ray center_ray(origin, forward);
  if (world.hit(center_ray, interval(0.001, infinity), rec)) {
    return std::max(0.1, rec.t);
  }
  return fallback_dist;
}

double scaled_defocus_angle(const camera& cam, const camera& default_cam) {
  if (default_cam.defocus_angle <= 0.0) {
    return 0.0;
  }
  double ref_tan = std::tan(deg_to_rad(default_cam.vfov * 0.5));
  double cur_tan = std::tan(deg_to_rad(cam.vfov * 0.5));
  if (cur_tan <= 1e-6) {
    return default_cam.defocus_angle;
  }
  double zoom_factor = std::clamp(ref_tan / cur_tan, 0.0, 1.5);
  return default_cam.defocus_angle * zoom_factor;
}

double render_scene(
    const hittable_list& world,
    camera& cam,
    std::vector<std::uint8_t>& pixels,
    int& img_w,
    int& img_h,
    SDL_Renderer* renderer,
    SDL_Texture*& texture,
    int& tex_w,
    int& tex_h) {
  auto t0 = std::chrono::steady_clock::now();
  cam.render_to_rgba(world, pixels, img_w, img_h);
  auto t1 = std::chrono::steady_clock::now();
  upload_frame(renderer, texture, tex_w, tex_h, pixels, img_w, img_h);
  return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

}

int main(int argc, char* argv[]) {
  (void)argc;
  (void)argv;

  hittable_list world;
  camera cam;
  build_default_scene(world, cam);
  const camera default_cam = cam;

  double default_yaw = 0.0;
  double default_pitch = 0.0;
  angles_from_forward(default_cam.lookat - default_cam.lookfrom, default_yaw, default_pitch);

  point3 pos = cam.lookfrom;
  double yaw = default_yaw;
  double pitch = default_pitch;
  float vfov = static_cast<float>(cam.vfov);
  float aspect_ratio = static_cast<float>(cam.aspect_ratio);
  float move_speed = 2.5f;
  float mouse_sens = 0.25f;
  bool defocus_enabled = (default_cam.defocus_angle > 0.0);
  bool has_moved = false;

  int init_w = cam.image_width;
  int init_h = std::max(1, static_cast<int>(cam.image_width / cam.aspect_ratio));

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
    std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
    return 1;
  }

  SDL_Window* window = SDL_CreateWindow(
      "Ray Tracing Sandbox",
      SDL_WINDOWPOS_CENTERED,
      SDL_WINDOWPOS_CENTERED,
      init_w,
      init_h,
      SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
  if (!window) {
    std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
    SDL_Quit();
    return 1;
  }

  SDL_Renderer* renderer = SDL_CreateRenderer(
      window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!renderer) {
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
  }
  if (!renderer) {
    std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  ImGui::StyleColorsDark();

  ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer2_Init(renderer);

  std::vector<std::uint8_t> pixels;
  int img_w = 0;
  int img_h = 0;
  SDL_Texture* texture = nullptr;
  int tex_w = 0;
  int tex_h = 0;

  double render_ms = render_scene(
      world, cam, pixels, img_w, img_h, renderer, texture, tex_w, tex_h);
  if (!texture) {
    std::cerr << "SDL_CreateTexture failed: " << SDL_GetError() << "\n";
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  bool is_preview = false;
  bool needs_final_render = false;
  bool dragging_look = false;
  auto last_interaction = std::chrono::steady_clock::now();
  auto prev_frame = std::chrono::steady_clock::now();
  bool running = true;

  while (running) {
    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - prev_frame).count();
    dt = std::clamp(dt, 0.0, 0.1);
    prev_frame = now;

    bool moved_this_frame = false;
    bool trigger_final_now = false;

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL2_ProcessEvent(&event);
      if (event.type == SDL_QUIT) {
        running = false;
      } else if (event.type == SDL_WINDOWEVENT &&
                 event.window.event == SDL_WINDOWEVENT_CLOSE &&
                 event.window.windowID == SDL_GetWindowID(window)) {
        running = false;
      } else if (event.type == SDL_MOUSEBUTTONDOWN &&
                 (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
        if (!io.WantCaptureMouse) {
          dragging_look = true;
        }
      } else if (event.type == SDL_MOUSEBUTTONUP &&
                 (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
        dragging_look = false;
      } else if (event.type == SDL_MOUSEMOTION && dragging_look) {
        yaw += event.motion.xrel * mouse_sens;
        pitch = std::clamp(pitch - event.motion.yrel * mouse_sens, -89.0, 89.0);
        moved_this_frame = true;
      } else if (event.type == SDL_MOUSEWHEEL && !io.WantCaptureMouse) {
        vfov = std::clamp(vfov - event.wheel.y * 3.0f, 10.0f, 150.0f);
        cam.vfov = vfov;
        moved_this_frame = true;
      }
    }

    if (!io.WantCaptureKeyboard) {
      const Uint8* keys = SDL_GetKeyboardState(nullptr);
      vec3 forward = forward_from_angles(yaw, pitch);
      vec3 world_up(0, 1, 0);
      vec3 right = unit_vector(cross(forward, world_up));
      vec3 delta(0, 0, 0);

      if (keys[SDL_SCANCODE_W]) delta += forward;
      if (keys[SDL_SCANCODE_S]) delta += -forward;
      if (keys[SDL_SCANCODE_D]) delta += right;
      if (keys[SDL_SCANCODE_A]) delta += -right;
      if (keys[SDL_SCANCODE_E] || keys[SDL_SCANCODE_SPACE]) delta += world_up;
      if (keys[SDL_SCANCODE_Q] || keys[SDL_SCANCODE_LCTRL]) delta += -world_up;

      if (delta.length_squared() > 0.0) {
        double speed = move_speed * (keys[SDL_SCANCODE_LSHIFT] ? 2.5 : 1.0);
        pos += unit_vector(delta) * (speed * dt);
        moved_this_frame = true;
      }
    }

    if (moved_this_frame) {
      has_moved = true;
      cam.lookfrom = pos;
      cam.lookat = pos + forward_from_angles(yaw, pitch);
      cam.vup = vec3(0, 1, 0);
      last_interaction = now;
      needs_final_render = true;
    }

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(8, 8), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(290, 310), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
    ImGui::Begin("Camera");

    ImGui::Text("Resolution: %d x %d%s", img_w, img_h, is_preview ? " (preview)" : "");
    ImGui::Text("Objects: %zu", world.objects.size());
    ImGui::Text("Render time: %.1f ms", render_ms);
    ImGui::Text("Pos: (%.2f, %.2f, %.2f)", pos.x(), pos.y(), pos.z());
    ImGui::Text("Yaw: %.1f  Pitch: %.1f", yaw, pitch);
    ImGui::Separator();
    ImGui::TextWrapped("WASD move, Q/E down/up, Drag look, Scroll FOV, Shift fast");
    ImGui::Separator();

    if (ImGui::SliderFloat("VFOV", &vfov, 10.0f, 150.0f, "%.1f deg")) {
      cam.vfov = vfov;
      needs_final_render = true;
      last_interaction = now;
    }
    trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

    if (ImGui::SliderFloat("Aspect Ratio", &aspect_ratio, 0.5f, 3.0f, "%.3f")) {
      cam.aspect_ratio = aspect_ratio;
      needs_final_render = true;
      last_interaction = now;
    }
    trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

    if (ImGui::SliderInt("Image Width", &cam.image_width, 100, 1280)) {
      needs_final_render = true;
      last_interaction = now;
    }
    trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

    if (ImGui::SliderInt("Samples / Pixel", &cam.samples_per_pixel, 1, 200)) {
      needs_final_render = true;
      last_interaction = now;
    }
    trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

    if (ImGui::SliderInt("Max Depth", &cam.max_depth, 1, 100)) {
      needs_final_render = true;
      last_interaction = now;
    }
    trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

    if (ImGui::Checkbox("Defocus Blur", &defocus_enabled)) {
      trigger_final_now = true;
    }

    ImGui::SliderFloat("Move Speed", &move_speed, 0.5f, 15.0f, "%.1f");
    ImGui::SliderFloat("Mouse Sens", &mouse_sens, 0.05f, 1.0f, "%.2f");

    ImGui::Separator();

    if (ImGui::Button("Render")) {
      trigger_final_now = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Camera")) {
      cam = default_cam;
      pos = cam.lookfrom;
      yaw = default_yaw;
      pitch = default_pitch;
      vfov = static_cast<float>(cam.vfov);
      aspect_ratio = static_cast<float>(cam.aspect_ratio);
      defocus_enabled = (default_cam.defocus_angle > 0.0);
      has_moved = false;
      trigger_final_now = true;
    }

    ImGui::End();

    if (trigger_final_now) {
      is_preview = false;
      needs_final_render = false;
      if (!defocus_enabled) {
        cam.defocus_angle = 0.0;
      } else if (!has_moved) {
        cam.defocus_angle = default_cam.defocus_angle;
        cam.focus_dist = default_cam.focus_dist;
      } else {
        cam.focus_dist = auto_focus_distance(
            world, cam.lookfrom, forward_from_angles(yaw, pitch), default_cam.focus_dist);
        cam.defocus_angle = scaled_defocus_angle(cam, default_cam);
      }
      render_ms = render_scene(
          world, cam, pixels, img_w, img_h, renderer, texture, tex_w, tex_h);
    } else if (moved_this_frame) {
      camera preview_cam = cam;
      preview_cam.image_width = std::min(cam.image_width, 400);
      preview_cam.samples_per_pixel = 1;
      preview_cam.max_depth = std::min(cam.max_depth, 8);
      preview_cam.defocus_angle = 0.0;
      is_preview = true;
      render_ms = render_scene(
          world, preview_cam, pixels, img_w, img_h, renderer, texture, tex_w, tex_h);
    } else if (needs_final_render && !dragging_look) {
      double idle_s = std::chrono::duration<double>(now - last_interaction).count();
      if (idle_s >= 0.25) {
        is_preview = false;
        needs_final_render = false;
        if (!defocus_enabled) {
          cam.defocus_angle = 0.0;
        } else if (!has_moved) {
          cam.defocus_angle = default_cam.defocus_angle;
          cam.focus_dist = default_cam.focus_dist;
        } else {
          cam.focus_dist = auto_focus_distance(
              world, cam.lookfrom, forward_from_angles(yaw, pitch), default_cam.focus_dist);
          cam.defocus_angle = scaled_defocus_angle(cam, default_cam);
        }
        render_ms = render_scene(
            world, cam, pixels, img_w, img_h, renderer, texture, tex_w, tex_h);
      }
    }

    ImGui::Render();

    int win_w = 0;
    int win_h = 0;
    SDL_GetRendererOutputSize(renderer, &win_w, &win_h);

    SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(renderer, 18, 20, 24, 255);
    SDL_RenderClear(renderer);

    SDL_Rect dst = compute_fit_rect(win_w, win_h, img_w, img_h);
    SDL_RenderCopy(renderer, texture, nullptr, &dst);

    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
  }

  SDL_DestroyTexture(texture);
  ImGui_ImplSDLRenderer2_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
