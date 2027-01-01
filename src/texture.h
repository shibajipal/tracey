#ifndef TEXTURE_H
#define TEXTURE_H

#include"tracey.h"
#include"stb_image.h"
#include<algorithm>
#include<iostream>
#include<memory>
#include<string>
#include<vector>

class texture {
  public:
    virtual ~texture() = default;
    virtual color value(double u, double v, const point3& p) const = 0;
};

class solid_color : public texture {
  public:
    solid_color(const color& albedo) : albedo(albedo) {}
    solid_color(double red, double green, double blue) : solid_color(color(red, green, blue)) {}

    color value(double u, double v, const point3& p) const override {
      return albedo;
    }

    color get_albedo() const {
      return albedo;
    }

  private:
    color albedo;
};

class image_texture : public texture {
  public:
    explicit image_texture(const std::string& filename) {
      load(filename);
    }

    explicit image_texture(const std::vector<std::string>& candidates) {
      for (const auto& path : candidates) {
        if (load(path)) {
          return;
        }
      }
      if (last_error.empty()) {
        last_error = "could not open any candidate path";
      }
      std::cerr << "ERROR: Could not load texture image from any candidate path.\n";
    }

    ~image_texture() override {
      if (data) {
        stbi_image_free(data);
      }
    }

    bool is_loaded() const {
      return data != nullptr;
    }

    const std::string& path() const {
      return filepath;
    }

    const std::string& error() const {
      return last_error;
    }

    color value(double u, double v, const point3& p) const override {
      if (!data || image_height <= 0 || image_width <= 0) {
        return color(0, 1, 1);
      }

      u = std::clamp(u, 0.0, 1.0);
      v = 1.0 - std::clamp(v, 0.0, 1.0);

      int i = std::clamp(static_cast<int>(u * image_width), 0, image_width - 1);
      int j = std::clamp(static_cast<int>(v * image_height), 0, image_height - 1);

      const unsigned char* pixel = data + j * bytes_per_scanline + i * bytes_per_pixel;
      constexpr double color_scale = 1.0 / 255.0;
      double r = pixel[0] * color_scale;
      double g = pixel[1] * color_scale;
      double b = pixel[2] * color_scale;
      return color(r * r, g * g, b * b);
    }

  private:
    unsigned char* data = nullptr;
    int image_width = 0;
    int image_height = 0;
    int bytes_per_pixel = 3;
    int bytes_per_scanline = 0;
    std::string filepath;
    std::string last_error;

    bool load(const std::string& filename) {
      int n = 0;
      unsigned char* loaded = stbi_load(filename.c_str(), &image_width, &image_height, &n, 3);
      if (!loaded) {
        const char* reason = stbi_failure_reason();
        last_error = reason ? reason : "failed to load";
        return false;
      }
      data = loaded;
      bytes_per_pixel = 3;
      bytes_per_scanline = image_width * bytes_per_pixel;
      filepath = filename;
      last_error.clear();
      return true;
    }
};

#endif
