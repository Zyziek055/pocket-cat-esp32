// Cat enclosure, dimensions in millimetres.
// Front exterior Z=0; rearward +Z. XY viewed from front, Y toward cat ears.
$fn=40;
part="assembly";
rear_extension=1.5;
w=54; h=74; depth=25.5+rear_extension; wall=2; seam=18;
fit=.3; lcd_z=5.5;
// Measured: visible screen surface to screen-facing PCB surface = 12 mm.
screen_surface_z=lcd_z-3;
screen_to_pcb=12;
pcb_z=screen_surface_z+screen_to_pcb;
// XIAO on screen-facing PCB side; USB exits left in the screen/front view.
// Retain the existing provisional 21 x 17.8 x 7 mm installed envelope.
xiao_z=pcb_z-3.5;
// Confirmed: socket edge nearest main PCB is 4 mm toward screen from PCB face.
// Nominal USB-C receptacle opening height; separate from full XIAO envelope.
usb_socket_height=2.56;
usb_socket_offset=4;
usb_z=pcb_z-usb_socket_offset-usb_socket_height/2;
usb_opening=[11.6,5]; // Requires a slimmer cable head.
usb_cable_head=[11,4.4]; // Provisional fit envelope, with 0.3 mm per-side clearance.
usb_corner_radius=.6;
usb_x=-25;
// Battery, buzzer and their fences follow the back wall. No shield or shield posts.
// Cable gaps wrap around both bottom corners into the side retaining walls.
battery_cable_gap=4;
battery_side_start=-8.8+.5+battery_cable_gap;
// Preserve the existing 0.2 mm gap between cap stem and switch actuator.
button_stem_z=2.78;
button_stem_length=pcb_z-5-.2-button_stem_z;
include <inputs.scad>
// Front-view X; closer pair appears left when viewed from the rear.
button_xy=pin_midpoints;
board_holes=[[-18,-28],[18,-28],[-18,28],[18,28]];
closure=[[-23.5,-32],[23.5,-32],[-23.5,32],[23.5,32]];
keeper_screws=[[-7,-32],[7,-32]];
module rr(a,b,r=5){offset(r=r) square([a-2*r,b-2*r],center=true);}
module slab(z,t,inset=0){translate([0,0,z]) linear_extrude(t) rr(w-2*inset,h-2*inset,5-inset);}
module box(s,p){translate(p) cube(s,center=true);}
module bore(p,z,t,d){translate([p[0],p[1],z]) cylinder(h=t,d=d);}
module post(p,z,t,d=5){bore(p,z,t,d);}
module usb_cut(){translate([usb_x,-3.97,usb_z])
 // Local X/Y become world Y/Z; extrusion runs through the left wall along X.
 rotate([90,0,90]) linear_extrude(16,center=true)
 rr(usb_opening[0],usb_opening[1],usb_corner_radius);
}
module ears(){for(x=[-17,17]) translate([x,34,0]) linear_extrude(5) hull(){translate([-7,-2]) circle(2);translate([7,-2]) circle(2);translate([x<0?-3:3,12]) circle(1.5);}}
module front(){difference(){union(){
 difference(){slab(0,seam);slab(wall,seam,wall);}
 ears();
 // Side-rooted ledges avoid long posts passing through LCD PCB.
 for(p=board_holes) hull(){post(p,pcb_z-2,2,5);post([p[0]<0?-24:24,p[1]],pcb_z-2,2,5);}
 for(p=closure) post(p,2,seam-2,5.8);
 for(p=keeper_screws) post(p,2,1.4,5);
 }
 translate([0,5,-1]) linear_extrude(4) rr(30,30,.6);
 for(p=button_xy) bore(p,-1,4,7.6);
 for(p=board_holes) bore(p,pcb_z-2.1,3,1.6);
 for(p=closure) bore(p,7,12,1.6);
 for(p=keeper_screws) bore(p,.6,4,1.6);
 usb_cut();
}}
module rear_world(){difference(){union(){
 difference(){slab(seam,depth-seam);slab(seam-.1,depth-seam-wall+.1,wall);}
 for(p=closure)post(p,seam,depth-wall-seam,5.8);
 // Noncompressive cell fences; edge toward cat ears is open.
 // Leave 4 mm along each side from the bottom wall's inner face; keep top ends.
 for(x=[-15.8,15.8])box([1,32.4-battery_side_start,4],
   [x,(32.4+battery_side_start)/2,depth-4]);
 // Gap measured from each end to the side fence's inner face (X=+/-15.3).
 box([2*(15.8-.5-battery_cable_gap),1,4],[0,-8.8,depth-4]);
 // Buzzer cradle with free horizontal tab channels.
 difference(){translate([0,-22,depth-6]) cylinder(h=4,d=24);translate([0,-22,depth-6.1]) cylinder(h=4.2,d=22);box([40,10,6],[0,-22,depth-4]);}
 }
 for(p=closure){bore(p,seam-.1,depth-seam+1,2.3);bore(p,depth-1.8,3,4.4);}
 usb_cut();
 for(x=[-4,0,4],y=[-26,-22,-18])bore([x,y],depth-2.1,3,2);
}}
module rear(){translate([0,0,depth])rotate([180,0,0]) rear_world();}
// Keep 1.3 mm exposed heads and fixed flanges; stems follow PCB height.
module cap_world(p){translate([p[0],p[1],0])union(){translate([0,0,-1.3])cylinder(h=3.32,d=7);translate([0,0,2])cylinder(h=.8,d=9.6);translate([0,0,button_stem_z])cylinder(h=button_stem_length,d=3);}}
module cap(){translate([0,0,1.3])cap_world([0,0]);}
module keeper(){difference(){union(){hull()for(p=button_xy)post(p,0,1.2,5);for(p=keeper_screws)hull(){post(p,0,1.2,5);post([p[0],-24.29],0,1.2,5);}}
 for(p=button_xy)bore(p,-.1,2,3.6);
 for(p=keeper_screws)bore(p,-.1,2,2.3);
}}
module lcd(){box([35,50,1.2],[0,5,lcd_z+.6]);box([33,33,3],[0,5,lcd_z-1.5]);}
module perf(){difference(){box([40,60,1],[0,0,pcb_z+.5]);for(p=board_holes)bore(p,pcb_z-.1,1.2,2.2);}}
module switches(){for(p=button_xy){box([6,6,3.5],[p[0],p[1],pcb_z-1.75]);bore(p,pcb_z-5,1.5,3);}}
module xiao(){box([21,17.8,7],[-10.5,-3.97,xiao_z]);}
module battery(){box([30,40,5],[0,12,depth-4.5]);}
module buzzer(){translate([0,-22,depth-6])cylinder(h=4,d=21);box([35,8,4],[0,-22,depth-4]);}
module components(rear_offset=0){color("green")lcd();color("gold")perf();color("black")switches();color("blue")xiao();translate([0,0,rear_offset]){color("silver")battery();color("purple")buzzer();}}
// Rear-mounted components follow the rear shell, leaving wiring space above the PCB.
module assembly(e=0){color([.3,.65,.7,.5])translate([0,0,-e])front();color([.7,.8,.9,.5])translate([0,0,e])rear_world();components(e);for(p=button_xy)color("coral")cap_world(p);translate([0,0,3.4])color("orange")keeper();}
if(part=="front")front();else if(part=="rear")rear();else if(part=="cap")cap();else if(part=="keeper")keeper();else if(part=="assembly")assembly();else if(part=="exploded")assembly(22);else if(part=="internal"){components();}else if(part=="collision"){
 intersection(){lcd();xiao();}intersection(){perf();xiao();}intersection(){switches();xiao();}
 intersection(){lcd();perf();}intersection(){lcd();switches();}intersection(){battery();xiao();}intersection(){battery();buzzer();}intersection(){front();rear_world();}
 intersection(){union(){lcd();perf();switches();xiao();battery();buzzer();}union(){front();rear_world();}}
}else if(part=="usb_probe")intersection(){box([12,usb_cable_head[0],usb_cable_head[1]],[usb_x,-3.97,usb_z]);union(){front();rear_world();lcd();perf();switches();battery();buzzer();}}
