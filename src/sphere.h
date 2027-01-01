#ifndef SPHERE_H
#define SPHERE_H

#include"tracey.h"
#include"hittable.h"

class sphere : public hittable {
  public:
    sphere(const point3& center, double radius, std::shared_ptr<material> mat) : center(center), radius(std::fmax(0, radius)), mat(mat) {}

    bool hit(const ray& r, interval ray_t, hit_record& rec) const override {
      vec3 orig_center = center - r.origin();

      auto a = r.direction().length_squared();
      auto h = dot(r.direction(), orig_center);
      auto c = orig_center.length_squared() - radius * radius;

      auto discriminant = (h * h) - (a * c);
      if (discriminant < 0)
        return false;

      auto sqrtd = std::sqrt(discriminant);

      auto root = (h - sqrtd) / a;
      if (!ray_t.surrounds(root)){
        root = (h + sqrtd) / a;
        if (!ray_t.surrounds(root)){
          return false;
      }}

      rec.t = root;
      rec.p = r.at(rec.t);
      vec3 outward_normal = (rec.p - center) / radius;
      rec.set_face_normal(r, outward_normal);
      get_sphere_uv(outward_normal, rec.u, rec.v);
      rec.mat = mat;

      return true;
    }

    point3 get_center() const { return center; }
    void set_center(const point3& c) { center = c; }
    double get_radius() const { return radius; }
    void set_radius(double r) { radius = std::fmax(0.01, r); }
    std::shared_ptr<material> get_material() const { return mat; }
    void set_material(std::shared_ptr<material> m) { mat = m; }

  private:
    point3 center;
    double radius;
    std::shared_ptr<material> mat;

    static void get_sphere_uv(const point3& p, double& u, double& v) {
      auto theta = std::acos(-p.y());
      auto phi = std::atan2(-p.z(), p.x()) + pi;

      u = phi / (2 * pi);
      v = theta / pi;
    }
};

#endif
