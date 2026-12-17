"""Construct the world-space triangle list for the coastal Vulkan example."""

from math import cos, pi, sin, sqrt, tau
from pathlib import Path
from random import Random
from struct import Struct


VERTEX = Struct("<12f")
IVORY = (1.0, 0.928, 0.796)
RED = (0.944, 0.211, 0.122)
IRON = (0.094, 0.135, 0.194)
BRASS = (0.899, 0.59, 0.285)
OAK = (0.536, 0.294, 0.174)
LIGHT = (1.0, 0.833, 0.357)
UP = (0.0, 1.0, 0.0)


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def subtract(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scale(a, factor):
    return tuple(x * factor for x in a)


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y * w - z * v, z * u - x * w, x * v - y * u


def unit(vector):
    return scale(vector, 1.0 / sqrt(sum(x * x for x in vector)))


def radial(angle):
    return cos(angle), 0, sin(angle)


def place(center, local, angle):
    """Rotate a local building detail about its vertical axis."""
    x, y, z = local
    return add(center, (x * cos(angle) - z * sin(angle), y, z * cos(angle) + x * sin(angle)))


class Mesh:
    """Each triangle has a constant material and independently shaded vertices."""

    def __init__(self):
        self.vertices = bytearray()

    def triangle(self, a, b, c, color, *, normal=None, ambient=1, emission=0, material=0):
        if normal is None:
            normal = unit(cross(subtract(b, a), subtract(c, a)))
        for position in (a, b, c):
            self.vertices.extend(VERTEX.pack(*position, material, *normal, ambient, *color, emission))

    def quad(self, a, b, c, d, color, **surface):
        self.triangle(a, b, c, color, **surface)
        self.triangle(a, c, d, color, **surface)

    def box(self, center, dimensions, color, angle=0, **surface):
        x, y, z = scale(dimensions, 0.5)
        points = [place(center, (i, j, k), angle) for k in (-z, z) for j in (-y, y) for i in (-x, x)]
        for indices in ((0, 2, 3, 1), (4, 5, 7, 6), (1, 3, 7, 5), (0, 4, 6, 2), (2, 6, 7, 3), (0, 1, 5, 4)):
            self.quad(*(points[index] for index in indices), color, **surface)

    def column(self, base, height, lower, upper, color, sides=16, **surface):
        """A truncated cone with a horizontal cap at each end."""
        top = add(base, (0, height, 0))
        for index in range(sides):
            u, v = radial(tau * index / sides), radial(tau * (index + 1) / sides)
            a, b = add(base, scale(u, lower)), add(base, scale(v, lower))
            c, d = add(top, scale(u, upper)), add(top, scale(v, upper))
            self.triangle(a, d, b, color, **surface)
            self.triangle(base, a, b, color, **surface)
            if upper > 0:
                self.triangle(a, c, d, color, **surface)
                self.triangle(top, d, c, color, **surface)

    def beam(self, start, end, radius, color, sides=6, **surface):
        """Extrude a circular section along a line between two endpoints."""
        axis = unit(subtract(end, start))
        across = unit(cross(axis, UP if abs(axis[1]) < 0.99 else (1, 0, 0)))
        vertical = cross(axis, across)
        offsets = [add(scale(across, radius * cos(tau * i / sides)), scale(vertical, radius * sin(tau * i / sides)))
                   for i in range(sides)]
        for a, b in zip(offsets, offsets[1:] + offsets[:1]):
            self.quad(add(start, a), add(start, b), add(end, b), add(end, a), color, **surface)


def lighthouse(mesh):
    """The tapered masonry tower supports a gallery and a glazed lantern room."""
    def center(y):
        return -2.48, y, 0.0

    def course(y, end, lower, upper, color, sides=32):
        mesh.column(center(y), end - y, lower, upper, color, sides)

    course(1.95, 2.42, 0.95, 0.87, (0.419, 0.403, 0.432))
    course(2.39, 2.50, 0.91, 0.91, IVORY)
    for y, end, color in [(2.5, 3.22, IVORY), (3.22, 3.94, RED), (3.94, 4.66, IVORY),
                          (4.66, 5.38, RED), (5.38, 6.05, IVORY)]:
        course(y, end, 0.85 - 0.078 * (y - 2.5), 0.85 - 0.078 * (end - 2.5), color)
    course(6.04, 6.24, 0.59, 0.83, IVORY)
    course(6.24, 6.34, 0.88, 0.88, IRON)
    course(6.34, 6.41, 0.50, 0.46, RED)
    course(6.41, 6.5, 0.48, 0.48, IRON)
    mesh.column(center(6.50), 0.62, 0.39, 0.39, LIGHT, 12, emission=1)
    for index in range(12):
        offset = scale(radial(tau * index / 12), 0.408)
        mesh.beam(add(center(6.47), offset), add(center(7.14), offset), 0.026, IRON)
    course(7.10, 7.19, 0.53, 0.53, IRON)
    course(7.19, 7.24, 0.64, 0.64, RED)
    course(7.24, 7.58, 0.64, 0.085, RED, 16)
    course(7.57, 7.69, 0.087, 0.083, BRASS)
    course(7.68, 7.98, 0.024, 0.013, IRON)
    for index in range(20):
        current = scale(radial(tau * index / 20), 0.816)
        following = scale(radial(tau * (index + 1) / 20), 0.816)
        mesh.beam(add(center(6.3), current), add(center(6.74), current), 0.017, IRON)
        for rail in (6.54, 6.74):
            mesh.beam(add(center(rail), current), add(center(rail), following), 0.018, IRON)
    for y in (2.88, 4.30, 5.72):
        radius = 0.85 - 0.078 * (y - 2.5)
        for bearing in (1.10, 2.67, 4.24, 5.81):
            angle = bearing - pi / 2
            mesh.box(add(center(y), scale(radial(bearing), radius)), (0.257, 0.412, 0.067), IRON, angle)
            mesh.box(add(center(y), scale(radial(bearing), radius + 0.04)), (0.158, 0.314, 0.01),
                     LIGHT, angle, emission=0.82)
            mesh.box(add(center(y - 0.22), scale(radial(bearing), radius + 0.025)), (0.324, 0.055, 0.13), IVORY, angle)
            mesh.box(add(center(y), scale(radial(bearing), radius + 0.053)), (0.185, 0.025, 0.019), IRON, angle)


def boulder(mesh, random, center, dimensions, color, sides=7):
    """Uneven rings enclose the main mass and the bevels of a basalt block."""
    width, height, depth = dimensions
    angle = random.uniform(0, tau)
    lean = random.uniform(-0.24, 0.24)
    radii = [random.uniform(0.82, 1.17) for _ in range(sides)]
    rings = []
    for level, radius in ((-1, 0.66), (-0.38, 1.0), (0.63, 0.89), (0.93, 0.6)):
        ring = []
        for i in range(sides):
            a = angle + tau * i / sides
            r = radius * radii[i] * random.uniform(0.94, 1.06)
            ring.append(add(center, (width * (cos(a) * r + lean * level),
                                     height * (level + random.uniform(-0.12, 0.12)), depth * sin(a) * r)))
        rings.append(ring)
    for index, (bottom, top) in enumerate(zip(rings, rings[1:])):
        for i in range(sides):
            tint = scale(color, random.uniform(0.9, 1.1))
            mesh.quad(bottom[i - 1], top[i - 1], top[i], bottom[i], tint, ambient=0.6 + index * 0.18)
    for i in range(sides):
        mesh.triangle(add(center, (lean * width, height, 0)), rings[-1][i], rings[-1][i - 1], color)


def island(mesh, random):
    stone = (0.407, 0.361, 0.393)
    grass = (0.439, 0.684, 0.299)
    base = (-2.26, 0, -0.44)
    top = []
    for index in range(26):
        a = tau * index / 26
        rim = add(base, (3.67 * cos(a), 2.16 + random.uniform(-0.07, 0.065), 2.30 * sin(a)))
        top.append(rim)
        location = add(base, (3.45 * cos(a), 0.31 if 0.46 < a < 0.88 else 0.73, 2.16 * sin(a)))
        boulder(mesh, random, location, (0.90, random.uniform(1.28, 1.55), 0.83),
                scale(stone, random.uniform(0.61, 1.17)), 6)
        for size in (0.83, 0.56, 0.34, 0.215):
            shift = random.uniform(-0.16, 0.16)
            distance = random.uniform(1, 1.8) + (0.85 - size)
            position = add(base, ((3.35 + distance) * cos(a + shift), -0.08, (1.84 + distance) * sin(a + shift)))
            height = random.uniform(0.66, 1.74) * size
            if position[0] > 0.6 and position[2] > 0.82:
                height *= 0.33
            boulder(mesh, random, position, (size * 1.48, height, size),
                    scale(stone, random.uniform(0.67, 1.07)))
    for i, point in enumerate(top):
        shade = scale(grass, random.uniform(0.91, 1.05))
        edge = add(point, (0, -0.27, 0))
        previous = top[i - 1]
        mesh.triangle((-2.26, 2.225, -0.44), point, previous, shade)
        mesh.quad(previous, point, edge, add(previous, (0, -0.27, 0)), shade)


def cottage(mesh):
    """A timber keeper's house with a standing-seam roof and glazed windows."""
    center = (-0.49, 2.19, 0.23)
    angle = 0.39

    def point(x, y, z):
        return place(center, (x, y, z), angle)

    def block(offset, size, color, **surface):
        mesh.box(point(*offset), size, color, angle, **surface)

    wall = (0.985, 0.802, 0.558)
    block((0, 0.05, 0), (2.08, 0.25, 1.44), (0.398, 0.371, 0.376))
    block((0, 0.58, 0), (1.98, 1.01, 1.29), wall)
    for side in (-1, 1):
        x = 0.99 * side
        mesh.triangle(point(x, 1.07, -0.645 * side), point(x, 1.64, 0), point(x, 1.07, 0.645 * side), wall)
        edge = side * 0.82
        mesh.quad(point(-1.14, 1.68, 0), point(1.14, 1.68, 0),
                  point(1.14, 0.96, edge), point(-1.14, 0.96, edge),
                  RED, normal=place((0, 0, 0), unit((0, 0.82, 0.72 * side)), angle))
        block((0, 0.94, edge), (2.31, 0.086, 0.048), (0.408, 0.113, 0.083))
        for i in range(15):
            seam = -1.13 + 2.26 * i / 14
            mesh.beam(point(seam, 1.69, 0), point(seam, 0.96, edge), 0.013, scale(RED, 0.77))
        for end in (-1, 1):
            beam = 1.14 * end
            mesh.beam(point(beam, 1.66, 0), point(beam, 0.936, edge), 0.044, IVORY)
    block((0, 1.687, 0), (2.33, 0.066, 0.071), scale(RED, 0.75))
    block((-0.66, 1.58, -0.22), (0.258, 0.82, 0.258), (0.547, 0.272, 0.194))
    block((-0.66, 1.996, -0.22), (0.34, 0.081, 0.34), IRON)
    block((0, 0.47, 0.662), (0.411, 0.773, 0.053), IVORY)
    block((0, 0.448, 0.692), (0.333, 0.701, 0.051), (0.057, 0.254, 0.317))
    block((0, 0.638, 0.724), (0.205, 0.175, 0.015), LIGHT, emission=0.92)
    for x in (-0.597, 0.597):
        block((x, 0.537, 0.666), (0.436, 0.486, 0.05), IVORY)
        block((x, 0.537, 0.694), (0.356, 0.412, 0.021), IRON)
        for u in (-0.082, 0.082):
            for v in (-0.094, 0.094):
                block((x + u, 0.537 + v, 0.708), (0.135, 0.16, 0.011), LIGHT, emission=0.96)
        for offset in (-0.287, 0.287):
            block((x + offset, 0.537, 0.673), (0.114, 0.463, 0.035), (0.068, 0.387, 0.419))
    for z in (-0.299, 0.299):
        block((1.004, 0.565, z), (0.046, 0.525, 0.394), IVORY)
        block((1.031, 0.565, z), (0.02, 0.422, 0.3), IRON)
        block((1.045, 0.565, z), (0.016, 0.339, 0.234), LIGHT, emission=0.93)
        block((1.055, 0.565, z), (0.023, 0.363, 0.022), IRON)
    for end in (-1, 1):
        block((0.974 * end, 0.55, 0.649), (0.084, 0.9, 0.042), IVORY)


def pine(mesh, random, base, height):
    bark = (0.28, 0.171, 0.133)
    leaves = random.choice([(0.065, 0.335, 0.271), (0.085, 0.425, 0.316), (0.146, 0.405, 0.248)])
    mesh.column(base, height * 0.84, height * 0.036, height * 0.008, bark, 7)
    for index, radius in enumerate((0.264, 0.221, 0.168, 0.116)):
        foot = add(base, (0, (0.168 + index * 0.182) * height, 0))
        tip = add(foot, (0, height * (0.40 - index * 0.031), 0))
        ring = []
        for branch in range(10):
            distance = radius * height * random.uniform(0.78, 1.04)
            angle = tau * branch / 10 + 0.4 * index
            ring.append(add(foot, (distance * cos(angle), height * random.uniform(-0.043, 0.04), distance * sin(angle))))
        for i in range(len(ring)):
            tint = scale(leaves, random.uniform(0.85, 1.15) * (0.71 + index * 0.14))
            mesh.triangle(ring[i - 1], tip, ring[i], tint)
            mesh.triangle(foot, ring[i - 1], ring[i], tint, ambient=0.6)


def woodlot(mesh, random):
    for x, z, height in [(-5.54, -0.52, 1.74), (-4.96, -1.14, 2.85), (-4.17, -0.9, 2.31),
                         (-4.67, 0.42, 1.62), (-3.86, 0.10, 1.11), (-3.73, -1.88, 1.64),
                         (-1.59, -1.77, 1.92), (-0.95, -1.23, 1.62), (-0.18, -1.98, 2.45),
                         (0.76, -1.31, 1.45), (1.015, -0.49, 0.926), (-5.10, 0.94, 0.86)]:
        pine(mesh, random, (x, 2.13, z), height)


def headlands(mesh, random):
    """Successive ridgelines leave a channel open towards the setting sun."""
    for z, color, heights in [
        (-67, (0.514, 0.405, 0.547), [7, 10, 7, 8, 5, 4, 6, 8, 7, 9, 6, 5, 1, -1, 0, 4, 6, 10, 13]),
        (-38, (0.381, 0.422, 0.556), [5, 6, 5, 7, 5, 4, 4, 5, 6, 5, 3, 1, -1, -2, -1, 3, 5, 7, 7]),
        (-19, (0.189, 0.395, 0.446), [5, 4, 3, 4, 2, 1, -2, -1, 3, 1, -1, -1, -2, -2, -1, 1, 3, 3, 5]),
    ]:
        distance = 20.5 - z
        ridges = [[], [], []]
        for i in range((len(heights) - 1) * 3):
            index, phase = divmod(i, 3)
            x = distance * (i - 25.5) * 0.018
            peak = heights[index] + (heights[index + 1] - heights[index]) * phase / 3 + random.uniform(-0.42, 0.42)
            ridges[0].append((x, peak, z + random.uniform(-1, 1)))
            ridges[1].append((x + random.uniform(-0.6, 0.6), peak * random.uniform(0.34, 0.73), z + random.uniform(0.7, 2.8)))
            ridges[2].append((x, -0.6, z + random.uniform(2.9, 4.2)))
        for top, bottom in zip(ridges, ridges[1:]):
            for i in range(1, len(top)):
                shade = scale(color, random.uniform(0.82, 1.06))
                mesh.quad(bottom[i - 1], bottom[i], top[i], top[i - 1], shade)


def gulls(mesh):
    """Swept pairs of wings with a bend at the wrist give each bird a different pose."""
    for x, y, z, span, lift, bank in [(2.37, 6.06, -4, 0.94, 0.069, 0.073), (1.11, 6.64, -7, 0.79, 0.125, -0.121),
                                      (3.64, 6.85, -8, 0.67, 0.12, -0.059), (2.98, 5.73, -6, 0.51, 0.142, -0.055),
                                      (-5.16, 6.23, -3, 0.52, 0.041, 0.08), (-6.42, 6.61, -4, 0.78, 0.178, -0.047)]:
        center = (x, y, z)
        for sign in (-1, 1):
            wrist = add(center, scale((sign * 0.225, 0.13 + sign * bank * 0.44, 0.038), span))
            tip = add(center, scale((sign * 0.5, lift + sign * bank, -0.032), span))
            lower = add(wrist, (0.0, -0.043 * span, -0.016))
            mesh.triangle(center, wrist, lower, IRON, normal=(0, 0, 1))
            mesh.triangle(lower, wrist, tip, IRON, normal=(0, 0, 1))


def sailboat(mesh):
    """The sails bow along their chords and the sheer rises towards the bow."""
    center = (5.48, 0, 3.48)
    angle = 0.50

    def point(x, y, z=0):
        return place(center, (x, y, z), angle)

    def hull(x, section, side):
        t = (x + 1.09) / 2.39
        height, width = section
        breadth = width * (0.48 + 0.78 * sin(pi * t)) * (1.0 - t ** 4)
        return point(x, height + 0.128 * (2.0 * t - 0.88) ** 2, side * breadth)

    timber = (0.553, 0.262, 0.136)
    navy = (0.059, 0.159, 0.273)
    sections = [(-0.27, 0.15), (0.077, 0.331), (0.143, 0.357), (0.31, 0.395), (0.359, 0.4)]
    for index in range(18):
        x1 = -1.09 + 2.39 * index / 18
        x2 = -1.09 + 2.39 * (index + 1) / 18
        for side in (-1, 1):
            for i, color in enumerate((navy, RED, navy, IVORY)):
                lower, upper = sections[i:i + 2]
                mesh.quad(hull(x1, lower, side), hull(x2, lower, side),
                          hull(x2, upper, side), hull(x1, upper, side), color,
                          normal=place((0, 0, 0), unit((0.8 * (index / 18) ** 3, -0.19, side)), angle))
        deck = sections[-1]
        mesh.quad(hull(x1, deck, 1), hull(x2, deck, 1), hull(x2, deck, -1), hull(x1, deck, -1), timber, normal=UP)
    mesh.box(point(-1.09, 0.16), (0.041, 0.525, 0.372), navy, angle)
    mesh.box(point(-0.11, 0.421), (0.79, 0.168, 0.534), IVORY, angle)
    mesh.box(point(-0.11, 0.505), (0.85, 0.044, 0.59), OAK, angle)
    for i in range(3):
        mesh.box(point(-0.33 + i * 0.23, 0.42, 0.274), (0.161, 0.093, 0.018), IRON, angle)
    mesh.beam(point(0, 0.35), point(0, 2.77), 0.028, OAK, 8)
    mesh.beam(point(-1.15, 0.68), point(0.03, 0.68), 0.024, timber)
    mesh.beam(point(-1.06, 0.46), point(0, 2.67), 0.007, IRON)
    mesh.beam(point(1.29, 0.49), point(0, 2.67), 0.007, IRON)
    mesh.triangle(point(0, 2.745), point(-0.48, 2.697, 0.047), point(0, 2.59), RED, emission=0.62)

    for side in (-1, 1):
        def cloth(row, column):
            fraction = row / 16
            u = column / 8
            remaining = 1.0 - fraction
            if side == -1:
                x = -0.057 - 1.05 * remaining * u
                y = 0.721 + 1.782 * fraction
            else:
                x = 0.083 + remaining * (0.08 + 1.011 * u)
                y = 0.69 + 1.718 * fraction - 0.146 * u * remaining
            return point(x, y, (0.206 * sin(u * pi) + 0.058 * u) * remaining)

        for row in range(16):
            for column in range(8):
                stripe = side == -1 and (row in (10, 11, 13) or column == 7)
                fabric = RED if stripe else IVORY
                a, b = cloth(row, column), cloth(row, column + 1)
                c, d = cloth(row + 1, column + 1), cloth(row + 1, column)
                normal = unit(cross(subtract(b, a), subtract(d, a)))
                mesh.quad(a, b, c, d, fabric, normal=scale(normal, side), emission=0.59)


def landing(mesh):
    """Timber treads and rope rails link the high part of the island to a short jetty."""
    angle = 0.235
    origin = (-0.035, 2.245, 1.563)

    def tread(index, side, raise_by):
        return place(origin, (0.197 * index, -0.146 * index + raise_by, side * 0.32), angle)

    for index in range(14):
        mesh.box(tread(index, 0, -0.045), (0.224, 0.085, 0.726), scale(OAK, 1.03 + 0.127 * (index % 3)), angle)
    for side in (-1, 1):
        mesh.beam(tread(0, side, -0.11), tread(13, side, -0.11), 0.067, OAK)
        for step in (0, 3, 6, 9, 12):
            mesh.beam(tread(step, side, -0.21), tread(step, side, 0.455), 0.038, OAK)
            mesh.beam(tread(step, side, 0.417), tread(step, side, 0.47), 0.045, IVORY)
            if step:
                mesh.beam(tread(step - 3, side, 0.412), tread(step, side, 0.412), 0.031, BRASS)
    for board in range(10):
        mesh.box((2.604 + board * 0.147, 0.313, 2.247), (0.138, 0.094, 1.16), scale(OAK, 1.09 + 0.088 * (board % 3)))
    for z in (1.773, 2.726):
        mesh.box((3.296, 0.229, z), (1.472, 0.094, 0.112), OAK)
        for x in (2.698, 3.874):
            mesh.column((x, -0.168, z), 0.812, 0.078, 0.072, OAK, 10)
            mesh.column((x, 0.549, z), 0.098, 0.075, 0.075, IVORY, 10)
    for i in range(20):
        a, b = tau * i / 20, tau * (i + 1) / 20
        mesh.beam((3.426 + cos(a) * 0.146, 0.257 + sin(a) * 0.146, 2.863),
                  (3.426 + cos(b) * 0.146, 0.257 + sin(b) * 0.146, 2.863), 0.043, RED if i % 5 < 3 else IVORY)


def ground_cover(mesh, random):
    """Tufts of grass, coastal shrubs and small clusters of flowers frame the footpath."""
    for x, z, radius in [(-5.42, 0.29, 0.33), (-4.64, 0.99, 0.24), (-4.36, 1.14, 0.27), (-3.65, 1.42, 0.21),
                         (-3.18, 1.03, 0.25), (-2.29, 1.63, 0.18), (-1.75, 1.43, 0.21), (-1.19, 1.15, 0.16),
                         (0.66, 0.33, 0.23), (1.03, 0.23, 0.18), (0.73, 0.62, 0.179)]:
        for i in range(6):
            center = (x + random.uniform(-radius, radius), 2.208, z + random.uniform(-radius, radius))
            size = random.uniform(0.55, 1.05) * radius
            color = random.choice([(0.21, 0.521, 0.231), (0.458, 0.659, 0.217), (0.117, 0.407, 0.297)])
            boulder(mesh, random, center, (size, 1.026 * size, size), color, 5)
        for i in range(16):
            base = (x + random.uniform(-0.42, 0.42), 2.183, z + random.uniform(0.02, 0.23))
            h = random.uniform(0.093, 0.318)
            for blade in range(4):
                a = random.uniform(-0.124, 0.124)
                tip = add(base, (a, h * random.uniform(0.61, 0.87), random.uniform(-0.11, 0.11)))
                mesh.triangle(base, add(base, (0.049, 0, -0.052)), tip, (0.455, 0.702, 0.238))
            if i % 2:
                bloom = random.choice([LIGHT, IVORY, (0.976, 0.398, 0.221)])
                mesh.column(add(base, (0, h * 0.78, 0)), 0.033, 0.019, 0.036, bloom, 5, emission=0.47)
    for index in range(5):
        mesh.box((-0.816 + 0.164 * index, 2.227, 0.92 + 0.141 * index), (0.346, 0.043, 0.225),
                 (0.885, 0.672, 0.434), -0.69)


def skerries(mesh, random):
    """Dark outcrops break the waterline at the feet of the distant cliffs."""
    for x, z in [(-11.2, -10.5), (-9.3, -10.1), (6.24, -19.47), (13.47, -12.2), (14.7, -11.3)]:
        size = random.uniform(0.72, 1.25)
        stone = (0.263, 0.318, 0.388)
        boulder(mesh, random, (x, 0.1, z), (size * 1.5, size * 0.54, size), stone)
        for i in range(9):
            h = random.uniform(0.61, 1.53) * size
            base = (x + random.uniform(-0.91, 0.91) * size, size * 0.31, z + random.uniform(-0.22, 0.22))
            pine(mesh, random, base, h)
        for i in range(6):
            rock = (x + random.uniform(-1.95, 1.95), -0.073, z + random.uniform(0.68, 1.66))
            boulder(mesh, random, rock, (0.48, random.uniform(0.18, 0.47), 0.41), stone, 5)


def ripples(mesh, random):
    """Short broken wave crests run past the rocks and the hull."""
    for center, radius, spread in [((-2.1, 0.014, -0.51), 5.73, 4.658), ((5.45, 0.012, 3.50), 1.398, 0.82)]:
        for i in range(76):
            angle = random.uniform(-0.44, 3.54)
            offset = random.uniform(0.0, 0.47)
            position = add(center, ((radius + offset) * cos(angle), random.uniform(0.0, 0.017),
                                    (spread + offset) * sin(angle)))
            length = random.uniform(0.043, 0.312)
            depth = random.uniform(0.012, 0.063)
            tint = random.choice([(0.377, 0.808, 0.81), (0.357, 0.698, 0.749), (0.831, 0.947, 0.927)])
            mesh.quad(add(position, (-length, 0, 0)), add(position, (0, 0, depth)),
                      add(position, (length, 0, 0)), add(position, (0, 0, -depth)), tint, normal=UP, ambient=0.88)


def sky_and_sea(mesh):
    """A clip-space sky triangle precedes the horizontal ocean surface."""
    mesh.triangle((-1, -1, 0), (3, -1, 0), (-1, 3, 0), IVORY, material=1, normal=UP)
    mesh.quad((-95, 0, -170), (-95, 0, 18), (95, 0, 18), (95, 0, -170), IVORY, material=2, normal=UP)


def main():
    mesh = Mesh()
    lighthouse(mesh)
    random = Random(729)
    island(mesh, random)
    cottage(mesh)
    woodlot(mesh, random)
    headlands(mesh, random)
    gulls(mesh)
    sailboat(mesh)
    landing(mesh)
    ground_cover(mesh, random)
    skerries(mesh, random)
    ripples(mesh, random)
    sky_and_sea(mesh)
    Path("coast.bin").write_bytes(mesh.vertices)
    print(f"{len(mesh.vertices) // (3 * VERTEX.size)} triangles")


if __name__ == "__main__":
    main()
