#include"default_scene.h"

#include<SDL.h>
#include"imgui.h"
#include"imgui_impl_sdl2.h"
#include"imgui_impl_sdlrenderer2.h"

#include<algorithm>
#include<chrono>
#include<cmath>
#include<cstdint>
#include<cstdio>
#include<cstring>
#include<fstream>
#include<iostream>
#include<string>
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

float linear_to_srgb_f(double c) {
  return static_cast<float>(std::sqrt(std::clamp(c, 0.0, 1.0)));
}

color srgb_to_linear_c(const float c[3]) {
  return color(double(c[0]) * c[0], double(c[1]) * c[1], double(c[2]) * c[2]);
}

std::string object_label(const hittable& obj, int idx) {
  if (!obj.name.empty()) {
    return obj.name;
  }
  return "Sphere " + std::to_string(idx);
}

int pick_object(const hittable_list& world, const ray& r) {
  hit_record temp_rec;
  double closest = infinity;
  int hit_idx = -1;
  for (std::size_t i = 0; i < world.objects.size(); i++) {
    if (world.objects[i]->hit(r, interval(0.001, closest), temp_rec)) {
      closest = temp_rec.t;
      hit_idx = static_cast<int>(i);
    }
  }
  return hit_idx;
}

bool save_ppm(
    const std::string& filename,
    const std::vector<std::uint8_t>& pixels,
    int img_w,
    int img_h) {
  if (filename.empty() || img_w <= 0 || img_h <= 0) {
    return false;
  }
  std::size_t expected = static_cast<std::size_t>(img_w) * img_h * 4;
  if (pixels.size() < expected) {
    return false;
  }
  std::ofstream out(filename);
  if (!out.is_open()) {
    return false;
  }
  out << "P3\n" << img_w << " " << img_h << "\n255\n";
  std::size_t count = static_cast<std::size_t>(img_w) * img_h;
  for (std::size_t i = 0; i < count; i++) {
    std::size_t idx = i * 4;
    out << static_cast<int>(pixels[idx + 0]) << " "
        << static_cast<int>(pixels[idx + 1]) << " "
        << static_cast<int>(pixels[idx + 2]) << "\n";
  }
  return out.good();
}

void sync_texture_path(
    const hittable_list& world,
    int selected_idx,
    char tex_path[256],
    std::string& tex_status) {
  tex_status.clear();
  if (selected_idx < 0 || selected_idx >= static_cast<int>(world.objects.size())) {
    return;
  }
  auto* sph = dynamic_cast<sphere*>(world.objects[selected_idx].get());
  if (!sph) {
    return;
  }
  auto* lamb = dynamic_cast<lambertian*>(sph->get_material().get());
  if (!lamb) {
    return;
  }
  auto* img_tex = dynamic_cast<image_texture*>(lamb->get_texture().get());
  if (img_tex && !img_tex->path().empty()) {
    std::snprintf(tex_path, 256, "%s", img_tex->path().c_str());
  }
}

void copy_cstr(char* dst, std::size_t dst_size, const std::string& src) {
  if (dst_size == 0) {
    return;
  }
  std::snprintf(dst, dst_size, "%s", src.c_str());
}

std::string trim_path_input(const std::string& raw) {
  std::size_t start = 0;
  std::size_t end = raw.size();
  while (start < end && (raw[start] == ' ' || raw[start] == '\t' || raw[start] == '\r' || raw[start] == '\n')) {
    start++;
  }
  while (end > start && (raw[end - 1] == ' ' || raw[end - 1] == '\t' || raw[end - 1] == '\r' || raw[end - 1] == '\n')) {
    end--;
  }
  if (end - start >= 2 &&
      ((raw[start] == '"' && raw[end - 1] == '"') ||
       (raw[start] == '\'' && raw[end - 1] == '\''))) {
    start++;
    end--;
  }
  return raw.substr(start, end - start);
}

std::shared_ptr<image_texture> try_load_texture(const std::string& raw_input, std::string& out_status) {
  std::string cleaned = trim_path_input(raw_input);
  if (cleaned.empty()) {
    out_status = "Enter a texture path first.";
    return nullptr;
  }

  std::vector<std::string> candidates;
  candidates.push_back(cleaned);
  bool is_abs = (cleaned.size() >= 2 && cleaned[1] == ':') ||
                cleaned[0] == '/' || cleaned[0] == '\\';
  if (!is_abs) {
    candidates.push_back("src/" + cleaned);
    candidates.push_back("assets/" + cleaned);
    candidates.push_back("../" + cleaned);
    candidates.push_back("../src/" + cleaned);
    candidates.push_back("../assets/" + cleaned);
  }

  auto loaded = std::make_shared<image_texture>(candidates);
  if (loaded->is_loaded()) {
    out_status = "Loaded " + loaded->path();
    return loaded;
  }
  out_status = "Failed: " + cleaned + " (" + loaded->error() + ")";
  return nullptr;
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

  int selected_idx = -1;
  int last_synced_idx = -1;
  int spawn_counter = 1;
  bool scroll_to_selected = false;
  char tex_path[256] = "";
  std::string tex_status;
  char save_path[256] = "sandbox_render.ppm";
  std::string save_status;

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
  bool left_down = false;
  bool right_down = false;
  bool drag_moved = false;
  int drag_start_x = 0;
  int drag_start_y = 0;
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
      } else if (event.type == SDL_MOUSEBUTTONDOWN) {
        if (!io.WantCaptureMouse) {
          if (event.button.button == SDL_BUTTON_LEFT) {
            left_down = true;
            drag_moved = false;
            drag_start_x = event.button.x;
            drag_start_y = event.button.y;
          } else if (event.button.button == SDL_BUTTON_RIGHT) {
            right_down = true;
          }
        }
      } else if (event.type == SDL_MOUSEBUTTONUP) {
        if (event.button.button == SDL_BUTTON_LEFT) {
          if (left_down && !drag_moved) {
            int win_w = 0;
            int win_h = 0;
            int out_w = 0;
            int out_h = 0;
            SDL_GetWindowSize(window, &win_w, &win_h);
            SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
            if (win_w > 0 && win_h > 0 && out_w > 0 && out_h > 0) {
              double px = event.button.x * (double(out_w) / win_w);
              double py = event.button.y * (double(out_h) / win_h);
              SDL_Rect dst = compute_fit_rect(out_w, out_h, img_w, img_h);
              if (dst.w > 0 && dst.h > 0) {
                double u = (px - dst.x) / double(dst.w);
                double v = (py - dst.y) / double(dst.h);
                if (u >= 0.0 && u <= 1.0 && v >= 0.0 && v <= 1.0) {
                  ray pick_ray = cam.get_picking_ray(u, v);
                  selected_idx = pick_object(world, pick_ray);
                  scroll_to_selected = (selected_idx >= 0);
                }
              }
            }
          }
          left_down = false;
          drag_moved = false;
        } else if (event.button.button == SDL_BUTTON_RIGHT) {
          right_down = false;
        }
      } else if (event.type == SDL_MOUSEMOTION) {
        if (left_down) {
          int dx = event.motion.x - drag_start_x;
          int dy = event.motion.y - drag_start_y;
          if (drag_moved || (dx * dx + dy * dy >= 16)) {
            drag_moved = true;
            yaw += event.motion.xrel * mouse_sens;
            pitch = std::clamp(pitch - event.motion.yrel * mouse_sens, -89.0, 89.0);
            moved_this_frame = true;
          }
        } else if (right_down) {
          yaw += event.motion.xrel * mouse_sens;
          pitch = std::clamp(pitch - event.motion.yrel * mouse_sens, -89.0, 89.0);
          moved_this_frame = true;
        }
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

    if (selected_idx != last_synced_idx) {
      sync_texture_path(world, selected_idx, tex_path, tex_status);
      last_synced_idx = selected_idx;
    }

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(8, 8), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(290, 390), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
    ImGui::Begin("Camera");

    ImGui::Text("Resolution: %d x %d%s", img_w, img_h, is_preview ? " (preview)" : "");
    ImGui::Text("Objects: %zu", world.objects.size());
    ImGui::Text("Render time: %.1f ms", render_ms);
    ImGui::Text("Pos: (%.2f, %.2f, %.2f)", pos.x(), pos.y(), pos.z());
    ImGui::Text("Yaw: %.1f  Pitch: %.1f", yaw, pitch);
    ImGui::Separator();
    ImGui::TextWrapped("Click select, Drag/Right-drag look, WASD move, Q/E down/up, Scroll FOV, Shift fast");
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

    ImGui::Separator();
    ImGui::InputText("PPM File", save_path, sizeof(save_path));
    if (ImGui::Button("Save PPM")) {
      if (save_ppm(save_path, pixels, img_w, img_h)) {
        save_status = std::string("Saved ") + save_path;
      } else {
        save_status = std::string("Failed to save ") + save_path;
      }
    }
    if (!save_status.empty()) {
      ImGui::TextWrapped("%s", save_status.c_str());
    }

    ImGui::End();

    int cur_win_w = init_w;
    int cur_win_h = init_h;
    SDL_GetWindowSize(window, &cur_win_w, &cur_win_h);
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(std::max(8, cur_win_w - 318)), 8.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(310, 480), ImGuiCond_FirstUseEver);
    ImGui::Begin("Scene");

    if (ImGui::Button("Add Sphere")) {
      vec3 forward = forward_from_angles(yaw, pitch);
      point3 spawn_pos = pos + forward * 4.0;
      auto new_mat = std::make_shared<lambertian>(color(0.75, 0.25, 0.25));
      auto new_sphere = std::make_shared<sphere>(spawn_pos, 0.5, new_mat);
      new_sphere->name = "Sphere " + std::to_string(spawn_counter++);
      world.add(new_sphere);
      selected_idx = static_cast<int>(world.objects.size()) - 1;
      scroll_to_selected = true;
      trigger_final_now = true;
    }
    ImGui::SameLine();
    bool can_delete = (selected_idx >= 0 && selected_idx < static_cast<int>(world.objects.size()));
    ImGui::BeginDisabled(!can_delete);
    if (ImGui::Button("Delete")) {
      world.objects.erase(world.objects.begin() + selected_idx);
      if (world.objects.empty()) {
        selected_idx = -1;
      } else if (selected_idx >= static_cast<int>(world.objects.size())) {
        selected_idx = static_cast<int>(world.objects.size()) - 1;
      }
      last_synced_idx = -1;
      trigger_final_now = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Text("(%zu)", world.objects.size());

    ImGui::BeginChild("ObjectList", ImVec2(0, 165), true);
    for (int i = 0; i < static_cast<int>(world.objects.size()); i++) {
      std::string label = object_label(*world.objects[i], i) + "##obj_" + std::to_string(i);
      bool is_selected = (i == selected_idx);
      if (ImGui::Selectable(label.c_str(), is_selected)) {
        selected_idx = i;
      }
      if (is_selected && scroll_to_selected) {
        ImGui::SetScrollHereY(0.5f);
        scroll_to_selected = false;
      }
    }
    ImGui::EndChild();

    ImGui::Separator();

    if (selected_idx >= 0 && selected_idx < static_cast<int>(world.objects.size())) {
      auto& obj = world.objects[selected_idx];
      char name_buf[128];
      copy_cstr(name_buf, sizeof(name_buf), obj->name);
      if (ImGui::InputText("Name", name_buf, sizeof(name_buf))) {
        obj->name = name_buf;
      }

      auto* sph = dynamic_cast<sphere*>(obj.get());
      if (sph) {
        point3 c = sph->get_center();
        float center_f[3] = {
            static_cast<float>(c.x()),
            static_cast<float>(c.y()),
            static_cast<float>(c.z())
        };
        if (ImGui::DragFloat3("Center", center_f, 0.05f, -2000.0f, 2000.0f, "%.2f")) {
          sph->set_center(point3(center_f[0], center_f[1], center_f[2]));
          needs_final_render = true;
          last_interaction = now;
        }
        trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

        float radius_f = static_cast<float>(sph->get_radius());
        if (ImGui::DragFloat("Radius", &radius_f, 0.02f, 0.05f, 1500.0f, "%.2f")) {
          sph->set_radius(radius_f);
          needs_final_render = true;
          last_interaction = now;
        }
        trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

        ImGui::Separator();

        auto mat = sph->get_material();
        auto* lamb = dynamic_cast<lambertian*>(mat.get());
        auto* met = dynamic_cast<metal*>(mat.get());
        auto* diel = dynamic_cast<dielectric*>(mat.get());

        int mat_type = 0;
        if (met) {
          mat_type = 1;
        } else if (diel) {
          mat_type = 2;
        }

        const char* mat_items[] = {"Lambertian", "Metal", "Dielectric"};
        int new_mat_type = mat_type;
        if (ImGui::Combo("Material", &new_mat_type, mat_items, 3) && new_mat_type != mat_type) {
          color kept_albedo(0.6, 0.6, 0.6);
          if (lamb) {
            if (auto* sc = dynamic_cast<solid_color*>(lamb->get_texture().get())) {
              kept_albedo = sc->get_albedo();
            }
          } else if (met) {
            kept_albedo = met->get_albedo();
          }

          if (new_mat_type == 0) {
            sph->set_material(std::make_shared<lambertian>(kept_albedo));
          } else if (new_mat_type == 1) {
            sph->set_material(std::make_shared<metal>(kept_albedo, 0.1));
          } else {
            sph->set_material(std::make_shared<dielectric>(1.5));
          }
          mat = sph->get_material();
          lamb = dynamic_cast<lambertian*>(mat.get());
          met = dynamic_cast<metal*>(mat.get());
          diel = dynamic_cast<dielectric*>(mat.get());
          tex_status.clear();
          trigger_final_now = true;
        }

        if (lamb) {
          auto tex = lamb->get_texture();
          auto* solid = dynamic_cast<solid_color*>(tex.get());
          auto* img_tex = dynamic_cast<image_texture*>(tex.get());
          bool using_image = (img_tex != nullptr);

          if (ImGui::Checkbox("Use Image Texture", &using_image)) {
            if (!using_image) {
              lamb->set_albedo(color(0.7, 0.7, 0.7));
              tex_status.clear();
              trigger_final_now = true;
            } else {
              auto loaded = try_load_texture(tex_path, tex_status);
              if (loaded) {
                lamb->set_texture(loaded);
                trigger_final_now = true;
              }
            }
            solid = dynamic_cast<solid_color*>(lamb->get_texture().get());
            img_tex = dynamic_cast<image_texture*>(lamb->get_texture().get());
          }

          if (solid) {
            color a = solid->get_albedo();
            float col[3] = {
                linear_to_srgb_f(a.x()),
                linear_to_srgb_f(a.y()),
                linear_to_srgb_f(a.z())
            };
            if (ImGui::ColorEdit3("Albedo", col)) {
              lamb->set_albedo(srgb_to_linear_c(col));
              needs_final_render = true;
              last_interaction = now;
            }
            trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();
          }

          bool load_pressed = ImGui::InputTextWithHint(
              "Texture Path",
              "image.png or path/to/image.png",
              tex_path,
              sizeof(tex_path),
              ImGuiInputTextFlags_EnterReturnsTrue);
          load_pressed |= ImGui::Button("Load Texture");
          if (load_pressed) {
            auto loaded = try_load_texture(tex_path, tex_status);
            if (loaded) {
              lamb->set_texture(loaded);
              trigger_final_now = true;
            }
          }
          if (img_tex && !img_tex->path().empty()) {
            ImGui::SameLine();
            ImGui::TextWrapped("%s", img_tex->path().c_str());
          }
          if (!tex_status.empty()) {
            ImGui::TextWrapped("%s", tex_status.c_str());
          }
        } else if (met) {
          color a = met->get_albedo();
          float col[3] = {
              linear_to_srgb_f(a.x()),
              linear_to_srgb_f(a.y()),
              linear_to_srgb_f(a.z())
          };
          if (ImGui::ColorEdit3("Albedo", col)) {
            met->set_albedo(srgb_to_linear_c(col));
            needs_final_render = true;
            last_interaction = now;
          }
          trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();

          float fuzz_f = static_cast<float>(met->get_fuzz());
          if (ImGui::SliderFloat("Fuzz", &fuzz_f, 0.0f, 1.0f, "%.2f")) {
            met->set_fuzz(fuzz_f);
            needs_final_render = true;
            last_interaction = now;
          }
          trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();
        } else if (diel) {
          float ior_f = static_cast<float>(diel->get_refractive_index());
          if (ImGui::SliderFloat("Refractive Index", &ior_f, 1.0f, 3.0f, "%.3f")) {
            diel->set_refractive_index(ior_f);
            needs_final_render = true;
            last_interaction = now;
          }
          trigger_final_now |= ImGui::IsItemDeactivatedAfterEdit();
        }
      } else {
        ImGui::TextWrapped("Selected object is not editable.");
      }
    } else {
      ImGui::TextWrapped("Click an object in the viewport or select one from the list.");
    }

    ImGui::End();

    bool actively_dragging = right_down || (left_down && drag_moved);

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
    } else if (needs_final_render && !actively_dragging) {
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
