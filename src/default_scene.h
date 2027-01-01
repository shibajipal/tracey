#ifndef DEFAULT_SCENE_H
#define DEFAULT_SCENE_H

#include"camera.h"
#include"hittable_list.h"
#include"material.h"
#include"sphere.h"
#include"tracey.h"

inline void build_default_scene(hittable_list& world, camera& cam) {
    world.clear();
    auto ground_material = std::make_shared<lambertian>(color(0.8, 0.8, 0.0));
    auto ground = std::make_shared<sphere>(point3(0,-1000,0), 1000, ground_material);
    ground->name = "Ground";
    world.add(ground);

    for (int a = -1; a < 1; a++) {
        for (int b = -1; b < 1; b++) {
            auto choose_mat = random_double();
            point3 center(a + 0.9*random_double(), 0.2, b + 0.9*random_double());

            if ((center - point3(4, 0.2, 0)).length() > 0.9) {
                std::shared_ptr<material> sphere_material;

                if (choose_mat < 0.8) {
                    // diffuse
                    auto albedo = color::random_vector() * color::random_vector();
                    sphere_material = std::make_shared<lambertian>(albedo);
                    world.add(std::make_shared<sphere>(center, 0.2, sphere_material));
                } else if (choose_mat < 0.95) {
                    // metal
                    auto albedo = color::random_vector(0.5, 1);
                    auto fuzz = random_double(0, 0.5);
                    sphere_material = std::make_shared<metal>(albedo, fuzz);
                    world.add(std::make_shared<sphere>(center, 0.2, sphere_material));
                } else {
                    // glass
                    sphere_material = std::make_shared<dielectric>(1.5);
                    world.add(std::make_shared<sphere>(center, 0.2, sphere_material));
                }
            }
        }
    }

    auto material1 = std::make_shared<dielectric>(1.5);
    auto sphere1 = std::make_shared<sphere>(point3(0, 1, 0), 1.0, material1);
    sphere1->name = "Glass Sphere";
    world.add(sphere1);

    auto material2 = std::make_shared<lambertian>(color(0.4, 0.2, 0.1));
    auto sphere2 = std::make_shared<sphere>(point3(-4, 1, 0), 1.0, material2);
    sphere2->name = "Diffuse Sphere";
    world.add(sphere2);

    auto material3 = std::make_shared<metal>(color(0.7, 0.6, 0.5), 0.0);
    auto sphere3 = std::make_shared<sphere>(point3(4, 1, 0), 1.0, material3);
    sphere3->name = "Metal Sphere";
    world.add(sphere3);


    cam.aspect_ratio      = 16.0 / 9.0;
    cam.image_width       = 960;
    cam.samples_per_pixel = 100;
    cam.max_depth         = 10;

    cam.vfov     = 20;
    cam.lookfrom = point3(13,2,3);
    cam.lookat   = point3(0,0,0);
    cam.vup      = vec3(0,1,0);

    cam.defocus_angle = 0.6;
    cam.focus_dist    = 10.0;  
  }

#endif
