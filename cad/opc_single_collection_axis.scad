// ===== params =====
theta_set     = 90;
theta0_deg    = 180-theta_set;
phi0_deg      = 0;
aperture_d    = 25;
aperture_dist = 8.61;

laser_len = 100;
ray_len   = 100;
pt_r      = 1;

// colors (visible fake for 980 nm)
ray_color    = [0.6, 0.0, 0.0, 0.3];     // deep red
solid_color  = [0.8, 0.8, 0.8];     // same for all solids
scatter_col  = [0.5, 0.5, 0.5, 0.3]; // transparent gray

// helpers
function vnorm(v) = v / sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
function collect_dir(th, ph) =
    vnorm([sin(th)*cos(ph), sin(th)*sin(ph), cos(th)]);

d = collect_dir(theta0_deg, phi0_deg);
disk_pos = d * aperture_dist;

function make_frame(dir) =
    let(
        seed  = (abs(dir.z) < 0.9) ? [0,0,1] : [1,0,0],
        right = vnorm(cross(seed, dir)),
        up    = cross(dir, right)
    ) [ right, up, dir ];

frame = make_frame(d);
right = frame[0];
up    = frame[1];
fwd   = frame[2];

module to_view() { rotate([0, -90, 0]) children(); }

// 1) laser beam (deep red)
to_view() color(ray_color) laser_beam_py();
module laser_beam_py() {
    cylinder(h=laser_len, r=0.6, $fn=48);
}

// 2) scatter region (transparent gray)
to_view() color(scatter_col) scatter_point_py();
module scatter_point_py() {
    sphere(r=pt_r, $fn=48);
}

// 3) outgoing ray (deep red)
to_view() color(ray_color) outgoing_ray_py();
module outgoing_ray_py() {
    multmatrix([
        [ right.x, up.x,  fwd.x, 0 ],
        [ right.y, up.y,  fwd.y, 0 ],
        [ right.z, up.z,  fwd.z, 0 ],
        [ 0,       0,     0,     1 ]
    ])
        cylinder(h=ray_len, r=0.4, $fn=32);
}

// 4) collection cone (gray solid)
to_view() color(ray_color) collection_cone_py();
module collection_cone_py() {
    alpha = atan((aperture_d/2)/aperture_dist);
    top_r = aperture_dist * tan(alpha);
    multmatrix([
        [ right.x, up.x,  fwd.x, 0 ],
        [ right.y, up.y,  fwd.y, 0 ],
        [ right.z, up.z,  fwd.z, 0 ],
        [ 0,       0,     0,     1 ]
    ])
        difference() {
            cylinder(h=aperture_dist,   r1=0, r2=top_r,      $fn=72);
            cylinder(h=aperture_dist+.1,r1=0, r2=top_r*0.85, $fn=72);
        }
}

// 5) collection disk (gray solid)
to_view() color(solid_color) collection_disk_py();
module collection_disk_py() {
    multmatrix([
        [ right.x, up.x,  fwd.x, disk_pos.x ],
        [ right.y, up.y,  fwd.y, disk_pos.y ],
        [ right.z, up.z,  fwd.z, disk_pos.z ],
        [ 0,       0,     0,     1 ]
    ])
        cylinder(h=1, r=aperture_d/2, center=true, $fn=72);
}