#include"tracey.h"
#include"hittable.h"
#include"hittable_list.h"
#include"sphere.h"
#include"camera.h"
#include<iostream>

int main(){
  hittable_list world;
  world.add(std::make_shared<sphere>(point3(0, 0, -1), 0.5));
  world.add(std::make_shared<sphere>(point3(0, -50.5, -1), 50));

  camera cam;
  cam.aspect_ratio = 16.0 / 9.0;
  cam.image_width = 400;
  cam.samples_per_pixel = 100;
  cam.max_depth = 50;

  cam.render(world);
}
