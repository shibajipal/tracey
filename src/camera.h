#ifndef CAMERA_H
#define CAMERA_H

#include"hittable.h"
#include"material.h"
#include<cstdint>
#include<vector>

class camera{
  public:
    double aspect_ratio = 1.0;
    int image_width = 100;
    int samples_per_pixel = 10;
    int max_depth = 10;

    double vfov     = 90;
    point3 lookfrom = point3(0, 0,  0);
    point3 lookat   = point3(0, 0, -1);
    vec3   vup      = vec3(0, 1, 0);

    double defocus_angle = 0;
    double focus_dist = 10;

    void render(const hittable& world){
      initialize();

      std::vector<color> framebuffer(static_cast<std::size_t>(image_width) * image_height);
      int completed = 0;

      #pragma omp parallel for schedule(dynamic, 1)
      for (int i = 0; i < image_height; i++){
        for (int j = 0; j < image_width; j++){
          color pixel_color(0, 0, 0);
          for (int sample = 0; sample < samples_per_pixel; sample++){
            ray r = get_ray(i, j);
            pixel_color += ray_color(r, max_depth, world);
          }
          framebuffer[static_cast<std::size_t>(i) * image_width + j] = pixel_samples_scale * pixel_color;
        }
        #pragma omp atomic
        completed++;

        #pragma omp critical
        {
          std::cerr << "\rRendering: " << (100.0 * completed / image_height) << "% complete" << std::flush;
        }
      }

      std::cout << "P3\n" << image_width << " " << image_height << "\n255\n";
      for (const auto& pixel : framebuffer){
        write_color(std::cout, pixel);
      }
      std::clog << "\rDone!                  \n";
    }

    void render_to_rgba(const hittable& world, std::vector<std::uint8_t>& out_rgba, int& out_width, int& out_height){
      initialize();

      out_width = image_width;
      out_height = image_height;
      out_rgba.resize(static_cast<std::size_t>(image_width) * image_height * 4);

      static const interval intensity(0.000, 0.999);
      #pragma omp parallel for schedule(dynamic, 1)
      for (int i = 0; i < image_height; i++){
        for (int j = 0; j < image_width; j++){
          color pixel_color(0, 0, 0);
          for (int sample = 0; sample < samples_per_pixel; sample++){
            ray r = get_ray(i, j);
            pixel_color += ray_color(r, max_depth, world);
          }

          color scaled = pixel_samples_scale * pixel_color;
          double r = linear_to_gamma(scaled.x());
          double g = linear_to_gamma(scaled.y());
          double b = linear_to_gamma(scaled.z());

          std::size_t idx = (static_cast<std::size_t>(i) * image_width + j) * 4;
          out_rgba[idx + 0] = static_cast<std::uint8_t>(255.999 * intensity.clamp(r));
          out_rgba[idx + 1] = static_cast<std::uint8_t>(255.999 * intensity.clamp(g));
          out_rgba[idx + 2] = static_cast<std::uint8_t>(255.999 * intensity.clamp(b));
          out_rgba[idx + 3] = 255;
        }
      }
    }

    ray get_picking_ray(double norm_x, double norm_y) const{
      int h = int(image_width / aspect_ratio);
      h = (h < 1) ? 1 : h;

      auto theta = degrees_to_radians(vfov);
      auto half_h = std::tan(theta / 2);
      auto viewport_height = 2 * half_h * focus_dist;
      auto viewport_width = viewport_height * (double(image_width) / h);

      vec3 cw = unit_vector(lookfrom - lookat);
      vec3 cu = unit_vector(cross(vup, cw));
      vec3 cv = cross(cw, cu);

      auto viewport_u = viewport_width * cu;
      auto viewport_v = viewport_height * -cv;

      auto viewport_upper_left = lookfrom - (focus_dist * cw) - viewport_u / 2 - viewport_v / 2;
      auto target = viewport_upper_left + (norm_x * viewport_u) + (norm_y * viewport_v);
      return ray(lookfrom, target - lookfrom);
    }

  private:
    int    image_height;
    double pixel_samples_scale;
    point3 center;
    point3 pixel00_loc;
    vec3   pixel_delta_u;
    vec3   pixel_delta_v;
    vec3   u, v, w;
    vec3   defocus_disk_u;
    vec3   defocus_disk_v;

    void initialize() {
      image_height = int(image_width / aspect_ratio);
      image_height = (image_height < 1) ? 1: image_height;
      
      pixel_samples_scale = 1.0 / samples_per_pixel;
      center = lookfrom;
      auto theta = degrees_to_radians(vfov);
      auto h = std::tan(theta / 2);
      auto viewport_height = 2 * h * focus_dist;
      auto viewport_width = viewport_height * (double(image_width) / image_height);

      w = unit_vector(lookfrom - lookat);
      u = unit_vector(cross(vup, w));
      v = cross(w, u);

      auto viewport_u = viewport_width  * u;
      auto viewport_v = viewport_height * -v;

      pixel_delta_u = viewport_u / image_width;
      pixel_delta_v = viewport_v / image_height;

      auto viewport_upper_left = center - (focus_dist * w) - viewport_u / 2 - viewport_v / 2;
      pixel00_loc = viewport_upper_left + 0.5 * (pixel_delta_u + pixel_delta_v);

      auto defocus_radius = focus_dist * std::tan(degrees_to_radians(defocus_angle / 2));
      defocus_disk_u = u * defocus_radius;
      defocus_disk_v = v * defocus_radius;
    }
    
    ray get_ray(int i, int j) const{
      auto offset = sample_square();
      auto pixel_sample = pixel00_loc + ((j + offset.x()) * pixel_delta_u) + ((i + offset.y()) * pixel_delta_v);
      auto ray_origin = (defocus_angle <= 0) ? center : defocus_disk_sample();
      auto ray_dir = pixel_sample - ray_origin;

      return ray(ray_origin, ray_dir);
    }

    vec3 sample_square() const {
      return vec3(random_double() - 0.5, random_double() - 0.5, 0);
    }

    point3 defocus_disk_sample() const{
      auto p = random_in_unit_disk();
      return center + (p[0] * defocus_disk_u) + (p[1] * defocus_disk_v);
    }

    color ray_color(const ray& r, int depth, const hittable& world) const{
      if (depth <= 0) return color(0, 0, 0);

      hit_record rec;

      if (world.hit(r, interval(0.001, infinity), rec)){
        ray scattered;
        color attenuation;
        if (rec.mat -> scatter(r, rec, attenuation, scattered))
          return attenuation * ray_color(scattered, (depth - 1), world);
        return color(0, 0, 0);
      }

      vec3 unit_direction = unit_vector(r.direction());
      auto a = 0.5 * (unit_direction.y() + 1.0);
      return (1.0 - a) * color(1.0, 1.0, 1.0) + a * color(0.5, 0.7, 1.0);
    }



};

#endif
