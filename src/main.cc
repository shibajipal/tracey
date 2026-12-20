#include"vec3.h"
#include"color.h"
#include"ray.h"
#include<iostream>

// helper function to check ray colliding with sphere
double check_sphere_hit(const point3& center, const ray& ray, double radius){
  vec3 orig_center = center - ray.origin();
  auto a = dot(ray.direction(), ray.direction());
  auto h = dot(ray.direction(), orig_center);
  auto c = dot(orig_center, orig_center) - radius * radius;
  
  auto discriminant = (h * h) - (a * c);
  if (discriminant >= 0){
    return (h - std::sqrt(discriminant)) / a;
  }
  else
    return -1.0;
}


// this is the color for a given scene ray
color ray_color(const ray& r){
  auto t = check_sphere_hit(point3(0, 0, -1), r, 0.5);
  if (t > 0.0){
    auto normal_vector = unit_vector(r.at(t) - vec3(0, 0, -1));
    return 0.5 * color(normal_vector.x() + 1, normal_vector.y() + 1, normal_vector.z() + 1);
  }

  vec3 unit_dir = unit_vector(r.direction());
  auto a = 0.5 * (unit_dir.y() + 1.0);
  return (1.0 - a) * color(1.0, 1.0, 1.0) + a * color(0.5, 0.7, 1.0);
}


int main(){

    // image setup
    auto aspect_ratio = 16.0 / 9.0;
    int image_width = 400.0;
    int image_height = int(image_width / aspect_ratio);
    image_height = (image_height < 1) ? 1 : image_height;

    // camera setup
    auto focal_length = 1.0;
    auto viewport_height = 2.0;
    auto viewport_width = viewport_height * (double(image_width) / image_height);
    auto camera_center = point3(0, 0, 0);
    
    // viewport setup
    auto viewport_u = vec3(viewport_width, 0, 0);
    auto viewport_v = vec3(0, -viewport_height, 0);

    auto pixel_delta_u = viewport_u / image_width;
    auto pixel_delta_v = viewport_v / image_height;

    auto viewport_upper_left = camera_center - vec3(0, 0, focal_length) - viewport_u / 2 - viewport_v / 2;
    auto pixel00_loc = viewport_upper_left + 0.5 * (pixel_delta_u + pixel_delta_v);

    // rendering phase
    std::cout << "P3\n" << image_width << " " << image_height << "\n255\n";

    for (int i = 0; i < image_height; i++){
      std::clog << "\rscanlines remaining: " << (image_height - i) << " " << std::flush;
        for (int j = 0; j < image_width; j++){
            auto pixel_center = pixel00_loc + (j * pixel_delta_u) + (i * pixel_delta_v);
            auto ray_dir = pixel_center - camera_center;
            ray r(camera_center, ray_dir);
            color pixel_color = ray_color(r);
            write_color(std::cout, pixel_color);
        }}
    
    std::clog << "\rDone!\n";


}
