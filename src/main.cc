#include"tracey.h"
#include"default_scene.h"

int main(){
  hittable_list world;
  camera cam;
  build_default_scene(world, cam);

  cam.render(world);
}
