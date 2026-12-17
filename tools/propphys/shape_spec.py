# shape_spec.py - PROPS i4 (2026-12-16): what fit_shapes.py and gen_shapes.py must know about a mesh that its triangles do not say. One line per prop
# that gets fitted boxes; {} = nothing special. Pieces are numbers in mesh_geom.pieces' order, the biggest first.
#   body = the pieces that are an open container's hollow (walls and a floor are tried too); clip, at, floor, rim, top, wall, n, square = its measures
#          where they are not to be read from the mesh. arch = handles, two legs and a back each; box = pieces that get a box of their own
#   open = its opening in numbers, read from the mesh by hand: half hidden by flaps, or a floor of slats
#   seam = why a ball 3 cm wide may find a way out of it between the boxes
#   lines = a start written out, in the form of gen_shapes.py's SHAPES; tol = a wider check than 2 cm, with the reason in loose
#   skip = pieces left out, with the reason in why. most = boxes allowed when 12 cannot do it
BAIL = "its wire handle has no box: no prop has a swinging handle"
SPEC = {
    "bucket_b": dict(body=[0], clip={"y": (-1, 0.36)}, skip=[1], why=BAIL),
    "bucket_a": dict(body=[0], skip=[1], why=BAIL),
    "bucket_medi_a": dict(body=[0], clip={"y": (-1, 0.42)}, skip=[1], why=BAIL),
    "chiv_bucket": dict(body=[0, 2, 3], clip={"y": (-1, 0.42)}, skip=[1], why=BAIL),
    "growler": dict(body=[0], clip={"x": (-1, 0.053)}),
    "cup_b": dict(body=[0]),
    "pottery_a": dict(body=[0]), "pottery_b": dict(body=[0]), "pottery_c": dict(body=[0], arch=[1, 2]), "pottery_d": dict(body=[0]),
    "pottery_f": dict(body=[0], arch=[1, 2]), "pottery_g": dict(body=[0]), "pottery_h": dict(body=[0]),
    "museum_wase_a": dict(body=[0], most=24), "museum_wase_b": dict(body=[0]), "museum_wase_c": dict(body=[0], seam="a tall vase with a neck of 8 cm"), "pumpkin#01": dict(body=[0]),
    "basket_a": dict(body=[0], most=17, tol=0.025, loose="wide and round"), "basket_aa": dict(body=[0], tol=0.027, n=(8,), loose="wide and round, with two handles", most=17, arch=[1, 2]), "basket_b_medi": dict(body=[0], arch=[1, 2]), "basket_c_medi": dict(body=[0], arch=[1, 2]),
    "basket_d": dict(body=[0], arch=[1]), "basket_b#01": dict(body=[0], tol=0.030, loose="1 m wide and bulging", most=24), "basket_c#01": dict(body=[0], square=True, tol=0.028, loose="1.2 m long with round corners", arch=[1, 2]),
    "box_plastic": dict(body=[0]), "stadium_trash_bin_a": dict(body=[0]), "dlc_wl_stadium_crate_bottom": dict(body=[0], square=True),
    "tools_box_b": dict(body=[1], box=[0]), "tools_box_d": dict(body=[1], box=[0]),
    "barrel_c": dict(body=[0], floor=0.83, n=(10,), most=15, grown=False, parts=False, tol=0.051, loose="its floor is the uneven heap of ash in it", skip=list(range(2, 14)), why="the burnt planks that stick out of it have no boxes"),
    "park_trash_bin_b": dict(body=[0], seam="a closed bin, nothing falls out of it but at the seams of its lid", tol=0.033, loose="wide and round, with a cone for a lid", most=20, lines=[("body", "pot", [0], {"y": (-1, 0.92)}, dict(at=(0.002, 0.002), n=8, ys=(0.04, 0.91), wall=0.0, pull=0.97, floor=(4, -0.01, 0.022))),
        ("lid", "pot", [0], {"y": (0.91, 1.075)}, dict(at=(0.002, 0.002), n=8, ys=(0.94, 1.03), wall=0.04, pull=0.97)),
        ("lid's hole", "pot", [0], {"y": (1.055, 1.09)}, dict(at=(0.002, 0.002), n=8, ys=(0.99, 1.07), wall=0.04, pull=0.97))]),
    "carton_box_b": dict(open=dict(at=(0.06, -0.005), rim=0.264, floor=0.011, half=(0.065, 0.25))), "carton_box_e": dict(open=dict(at=(0.06, -0.005), rim=0.264, floor=0.011, half=(0.065, 0.25))),
    "crate_b": dict(open=dict(at=(0.0, 0.0), rim=0.149, floor=0.023, half=(0.49, 0.30))), "crate_medi_b_opened": dict(body=list(range(9)), square=True, seam="gaps between its planks", tol=0.027, loose="the splintered edges of its end planks", lines=[("floor", "box", [0], {"y": (-1, 0.05)}, {}), ("wall", "box", [0], {"x": (0.655, 1), "z": (-0.33, 0.33)}, {}),
        ("wall", "box", [0], {"x": (-1, -0.66), "z": (-0.33, 0.33)}, {}), ("wall", "box", [1], {}, {}), ("wall", "box", [6], {}, {}), ("wall", "box", [0, 5], {"z": (0.355, 1)}, {}), ("wall", "box", [0, 8], {"z": (-1, -0.36)}, {})] + [("post", "box", [k], {}, {}) for k in (2, 3, 4, 7)]),
}

# drawn with the very same points as another (checked): the same boxes
SAME = {"dlc_wl_bucket_a": "bucket_b", "dlc_bucket_a": "chiv_bucket", "basket_a_medi": "basket_aa", "basket_bb": "basket_b_medi", "basket_cc": "basket_c_medi", "dlc_wl_barrel_c": "barrel_c"}
