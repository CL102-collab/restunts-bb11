#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "extended_routes.h"
#include "extended_checkpoints.h"
#include "../c/externs.h"
#include "../c/game_input.h"
#include "../c/car/car_resources.h"
#include "../c/state_internal.h"
#include "../c/track/track_objects.h"
#include "../c/track/trackdata_layout.h"
#include "../c/track/track_collision.h"
#include "../c/extended/extended_track.h"
#include "../c/extended/extended_geometry.h"
#include "../c/extended/extended_owoot_internal.h"
#include "../c/extended/roll_ramp.h"

#undef memcpy

/* ISO C math declarations use the shared floating-point type aliases. */
extern legacy_f64 fabs(legacy_f64);
extern legacy_f64 sqrt(legacy_f64);
extern legacy_f64 atan(legacy_f64);
extern legacy_f64 fmin(legacy_f64, legacy_f64);
extern legacy_f64 fmax(legacy_f64, legacy_f64);

#define GENGHOST_ROUTE_NODE_COUNT EXTENDED_TRACK_ROUTE_CAPACITY
#define GENGHOST_OVERPASS_LOWER_SUBTYPE 1U
#define GENGHOST_ROUTE_SUBTYPE_MASK 15U
#define GENGHOST_ROUTE_CENTER_INDEX 0U
#define GENGHOST_ROUTE_FIRST_EDGE_INDEX 1U
#define GENGHOST_ROUTE_SECOND_EDGE_INDEX 2U
#define GENGHOST_ROUTE_AVERAGE_SHIFT 1U
#define GENGHOST_BARREL_APPROACH_SPEED 100.0
#define GENGHOST_BARREL_APPROACH_DISTANCE (3.0 * TRACK_TILE_SIZE)
#define GENGHOST_BARREL_LATERAL_LIMIT 0.8
#define GENGHOST_BARREL_LANDING_DISTANCE (2.0 * TRACK_TILE_SIZE)
#define GENGHOST_ROUTE_MEMORY_LIMIT ((size_t)512U * 1024U * 1024U)
#define GENGHOST_ANGLE_SCALE (ANGLE_FULL_TURN / 6.28318530717958647693)
/* Native physics: speed*1408/15360 fixed-position units, divided by 64. */
#define GENGHOST_MPH_TRAVEL (11.0 / 30.0)

static legacy_f64 bounded(legacy_f64 value, legacy_f64 minimum, legacy_f64 maximum)
{
	return value < minimum ? minimum : value > maximum ? maximum : value;
}

static void route_error(legacy_char *error, size_t error_size, const legacy_char *message)
{
	if (error != NULL && error_size != 0U) {
		(void)snprintf(error, error_size, "%s", message);
	}
}

static const struct CSTRK_OBJECT *route_placed_object(legacy_int piece)
{
	if (!extended_track_active()) {
		return NULL;
	}
	return extended_track_object_for_id((legacy_u8)track_route_columns[piece],
										(legacy_u8)track_route_rows[piece],
										(legacy_u8)track_route_element_ids[piece]);
}

/* Search geometry needs concrete terrain heights; the opponent API retains
 * unspecified-height sentinels so its steering can remain horizontal-only. */
static void route_geometry_heights(const struct CSTRK_OBJECT *placed, struct VECTOR *geometry)
{
	if (!placed) {
		return;
	}
	struct VECTOR origin;
	extended_geometry_object_origin(extended_track_model(), placed, &origin);
	legacy_u8 resolved = 0;
	for (legacy_u8 edge = GENGHOST_ROUTE_FIRST_EDGE_INDEX; edge <= GENGHOST_ROUTE_SECOND_EDGE_INDEX;
		 edge++) {
		if (geometry[edge].y == ROUTE_POINT_HEIGHT_UNSPECIFIED) {
			geometry[edge].y = LEGACY_S16_WRAP_ADD(
				origin.y, extended_geometry_object_grade(
							  placed, LEGACY_S16_WRAP_SUB(geometry[edge].x, origin.x),
							  LEGACY_S16_WRAP_SUB(geometry[edge].z, origin.z)));
			resolved = 1;
		}
	}
	if (resolved) {
		legacy_s16 first = geometry[GENGHOST_ROUTE_FIRST_EDGE_INDEX].y;
		legacy_s16 second = geometry[GENGHOST_ROUTE_SECOND_EDGE_INDEX].y;
		geometry[GENGHOST_ROUTE_CENTER_INDEX].y =
			LEGACY_S16_WRAP_ADD(first, LEGACY_S16_SAR(LEGACY_S16_WRAP_SUB(second, first),
													  GENGHOST_ROUTE_AVERAGE_SHIFT));
	}
}

static const struct TRKOBJINFO *route_piece_info(legacy_int piece)
{
	legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
	legacy_uint subtype =
		(legacy_u8)track_route_traversal_flags[piece] & GENGHOST_ROUTE_SUBTYPE_MASK;
	const struct TRKOBJINFO *blocks = trkObjectList[tile].ss_trkObjInfoPtr;
	if (extended_track_active()) {
		blocks = extended_track_route_info((legacy_u8)track_route_columns[piece],
										   (legacy_u8)track_route_rows[piece], (legacy_u16)tile);
	}
	return blocks ? &blocks[subtype] : NULL;
}

/* Search geometry retains authored corners without AI steering subdivisions,
 * and excludes the AI-only launch tangent beyond the barrel-ramp lip. */
static legacy_u8 route_geometry_count(legacy_int piece, const struct TRKOBJINFO *info)
{
	const struct CSTRK_OBJECT *placed = route_placed_object(piece);
	if (placed) {
		if (placed->roll_ramp) {
			return ROLL_RAMP_SUPPORTED_ROUTE_POINT_COUNT;
		}
		const struct TRACKOBJECT *native =
			&trkObjectList[(legacy_u8)track_route_element_ids[piece]];
		if (native->ss_physicalModel == PHYSICAL_MODEL_SHARP_CORNER) {
			legacy_u8 subtype =
				(legacy_u8)track_route_traversal_flags[piece] & GENGHOST_ROUTE_SUBTYPE_MASK;
			return (legacy_u8)native->ss_trkObjInfoPtr[subtype].route_point_count;
		}
	}
	return (legacy_u8)info->route_point_count;
}

static void route_piece_dimensions(legacy_int piece, legacy_uint *width, legacy_uint *height)
{
	const struct CSTRK_OBJECT *placed = route_placed_object(piece);
	if (placed) {
		*width = placed->width;
		*height = placed->height;
		return;
	}
	legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
	legacy_uint flags = (legacy_u8)trkObjectList[tile].ss_multiTileFlag;
	*width = 1U + !!(flags & MULTI_TILE_COLUMN_EDGE_FLAG);
	*height = 1U + !!(flags & MULTI_TILE_ROW_EDGE_FLAG);
}

void extended_genghost_route_piece_frame(legacy_int piece, legacy_f64 *x, legacy_f64 *z,
										 legacy_s16 *orientation)
{
	legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
	const struct TRACKOBJECT *definition = &trkObjectList[tile];
	const struct CSTRK_OBJECT *placed = route_placed_object(piece);
	*orientation = definition->ss_rotY;
	if (placed) {
		*x = (placed->x + placed->width * 0.5) * TRACK_TILE_SIZE;
		*z = (extended_track_height() - placed->y - placed->height * 0.5) * TRACK_TILE_SIZE;
		if (placed->roll_ramp) {
			*orientation = roll_ramp_orientation(placed);
		}
		return;
	}
	*x = track_object_base_x(definition, (legacy_u8)track_route_columns[piece]);
	*z = track_object_base_z(definition, (legacy_u8)track_route_rows[piece]);
}

legacy_f64 extended_genghost_route_piece_height(legacy_int piece, legacy_f64 x, legacy_f64 z)
{
	const struct CSTRK_OBJECT *placed = route_placed_object(piece);
	if (!placed) {
		return 0.0;
	}
	struct VECTOR origin;
	extended_geometry_object_origin(extended_track_model(), placed, &origin);
	legacy_f64 center_x, center_z;
	legacy_s16 orientation;
	extended_genghost_route_piece_frame(piece, &center_x, &center_z, &orientation);
	return origin.y + extended_geometry_support_grade(placed, (legacy_s16)(x - center_x),
													  (legacy_s16)(z - center_z));
}

void extended_genghost_route_target_height(struct GENGHOST_WAYPOINT *target)
{
	if (route_placed_object(target->piece)) {
		target->y = extended_genghost_route_piece_height(target->piece, target->x, target->z);
		target->height_specified = 1;
	}
}

static legacy_int route_piece_surface(legacy_int piece)
{
	legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
	const struct CSTRK_OBJECT *placed = route_placed_object(piece);
	if (placed) {
		legacy_uint subtype =
			(legacy_u8)track_route_traversal_flags[piece] & GENGHOST_ROUTE_SUBTYPE_MASK;
		return trkObjectList[tile].ss_physicalModel == PHYSICAL_MODEL_OVERPASS &&
					   subtype == GENGHOST_OVERPASS_LOWER_SUBTYPE
				   ? placed->lower_surface
				   : placed->surface;
	}
	return trkObjectList[tile].ss_surfaceType;
}

static legacy_f64 wheelbase(void)
{
	legacy_f64 front =
		((legacy_f64)simd_player.wheel_coords[0].z + simd_player.wheel_coords[1].z) / 2.0;
	legacy_f64 rear =
		((legacy_f64)simd_player.wheel_coords[2].z + simd_player.wheel_coords[3].z) / 2.0;
	return bounded(fabs(front - rear) / 64.0, 20.0, 160.0);
}

static legacy_int stunt_model(legacy_int model)
{
	return model == PHYSICAL_MODEL_LOOP || model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A ||
		   model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_B ||
		   model == PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT;
}

static legacy_f64 point_curvature(const struct GENGHOST_WAYPOINT *a,
								  const struct GENGHOST_WAYPOINT *b,
								  const struct GENGHOST_WAYPOINT *c)
{
	legacy_f64 abx = b->x - a->x, abz = b->z - a->z;
	legacy_f64 bcx = c->x - b->x, bcz = c->z - b->z;
	legacy_f64 acx = c->x - a->x, acz = c->z - a->z;
	legacy_f64 product =
		sqrt((abx * abx + abz * abz) * (bcx * bcx + bcz * bcz) * (acx * acx + acz * acz));
	return product > 1.0 ? 2.0 * fabs(abx * bcz - abz * bcx) / product : 0.0;
}

static void route_speed_limits(struct GENGHOST_ROUTE *route)
{
	legacy_f64 axle_length = wheelbase();
	for (size_t i = 0; i < route->point_count; i++) {
		struct GENGHOST_WAYPOINT *point = &route->points[i];
		legacy_int surface = route_piece_surface(point->piece);
		/* Resource surface codes are zero-based, CARSTATE contact codes are
		 * one-based. A negative model surface is an alternating paved piece. */
		if (surface < 0 || surface > 2) {
			surface = 0;
		}
		legacy_f64 grip =
			(legacy_f64)simd_player.grip * 2.0 * simd_player.surface_grip[surface] / 256.0;
		if (grip < 1.0) {
			grip = 1200.0;
		}
		point->surface = surface;
		point->speed = 250.0;
		if (point->roll_ramp) {
			point->speed = GENGHOST_BARREL_APPROACH_SPEED;
		} else if (stunt_model(point->physical_model)) {
			/* Loop/corkscrew projection doubles back in x/z. Treating it as
			 * a hairpin would brake until the car falls off the ceiling. */
			point->speed =
				point->physical_model == PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT ? 105.0 : 125.0;
		} else if (i > 0U && i + 1U < route->point_count &&
				   !stunt_model(route->points[i - 1U].physical_model) &&
				   !stunt_model(route->points[i + 1U].physical_model)) {
			legacy_f64 curvature =
				point_curvature(&route->points[i - 1U], point, &route->points[i + 1U]);
			legacy_f64 angle = 4.0 * atan(axle_length * curvature) * GENGHOST_ANGLE_SCALE;
			if (angle > 2.0) {
				point->speed = bounded(sqrt(512.0 * grip / (angle + 8.0)) * GENGHOST_CORNER_RESERVE,
									   30.0, 250.0);
			}
		}
		if (point->physical_model == PHYSICAL_MODEL_ELEVATED_CORNER) {
			point->speed = fmin(point->speed, 78.0);
		}
		if (point->physical_model == PHYSICAL_MODEL_SLALOM) {
			point->speed = fmin(point->speed, 65.0);
		}
	}
}

static legacy_int append_route(struct GENGHOST_ROUTES *set, size_t *capacity,
							   const legacy_int *path, size_t depth, size_t *bytes,
							   const legacy_u8 *portals, legacy_u8 checkpoint_color,
							   legacy_char *error, size_t error_size)
{
	size_t point_count = 0U;
	for (size_t i = 0; i <= depth; i++) {
		legacy_int piece = i == depth ? 0 : path[i];
		const struct TRKOBJINFO *info = route_piece_info(piece);
		if (info == NULL || info->route_point_count <= 0) {
			route_error(error, error_size,
						"Track route contains a piece without usable driving geometry.");
			return -1;
		}
		point_count += portals && portals[i] ? 1U : route_geometry_count(piece, info);
	}
	size_t required =
		(depth + 1U) * (sizeof(legacy_int) + 1U) + point_count * sizeof(struct GENGHOST_WAYPOINT);
	if (required > GENGHOST_ROUTE_MEMORY_LIMIT || *bytes > GENGHOST_ROUTE_MEMORY_LIMIT - required) {
		route_error(error, error_size,
					"Enumerating every route exceeds the 512 MiB route-memory limit; no "
					"combinations were silently discarded.");
		return -1;
	}
	if (set->count == *capacity) {
		size_t next = *capacity == 0U ? 8U : *capacity * 2U;
		if (next > GENGHOST_ROUTE_MEMORY_LIMIT / sizeof(*set->routes)) {
			route_error(error, error_size, "Too many route combinations to represent safely.");
			return -1;
		}
		void *allocation = realloc(set->routes, next * sizeof(*set->routes));
		if (allocation == NULL) {
			route_error(error, error_size,
						"Out of memory while enumerating all route combinations.");
			return -1;
		}
		set->routes = allocation;
		*capacity = next;
	}
	struct GENGHOST_ROUTE route;
	memset(&route, 0, sizeof(route));
	route.pieces = malloc((depth + 1U) * sizeof(*route.pieces));
	route.points = calloc(point_count, sizeof(*route.points));
	if (portals) {
		route.portals = malloc(depth + 1U);
		if (route.portals) {
			memcpy(route.portals, portals, depth + 1U);
		}
	}
	if (route.pieces == NULL || route.points == NULL || (portals && !route.portals)) {
		free(route.pieces);
		free(route.points);
		free(route.portals);
		route_error(error, error_size, "Out of memory while expanding route driving geometry.");
		return -1;
	}
	memcpy(route.pieces, path, depth * sizeof(*path));
	route.pieces[depth] = 0;
	route.piece_count = depth + 1U;
	route.checkpoint_colors = checkpoint_color;
	for (size_t i = 0; i < route.piece_count; i++) {
		legacy_int piece = route.pieces[i];
		legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
		const struct TRKOBJINFO *info = route_piece_info(piece);
		const struct CSTRK_OBJECT *placed = route_placed_object(piece);
		legacy_uint geometry_count = route_geometry_count(piece, info);
		for (legacy_uint j = 0; j < (portals && portals[i] ? 1U : geometry_count); j++) {
			legacy_uint sample = j;
			if (placed && trkObjectList[tile].ss_physicalModel == PHYSICAL_MODEL_SHARP_CORNER) {
				sample = j * ((legacy_u8)info->route_point_count - 1U) / (geometry_count - 1U);
			}
			/* The native API writes center, two edges, and a word at byte 18. */
			struct VECTOR geometry[ROUTE_GEOMETRY_POINT_COUNT];
			(void)get_track_route_point((legacy_s16)piece, geometry, (legacy_s16)sample, NULL);
			route_geometry_heights(placed, geometry);
			struct GENGHOST_WAYPOINT point;
			memset(&point, 0, sizeof(point));
			point.x = geometry[0].x;
			point.y = geometry[0].y;
			point.z = geometry[0].z;
			if (placed) {
				legacy_f64 center_x, center_z;
				legacy_s16 orientation;
				extended_genghost_route_piece_frame(piece, &center_x, &center_z, &orientation);
				point.x = extended_geometry_unwrap(geometry[0].x, (legacy_s32)center_x);
				point.z = extended_geometry_unwrap(geometry[0].z, (legacy_s32)center_z);
				point.roll_ramp = placed->roll_ramp;
				point.tunnel_slalom = placed->tunnel_slalom;
			}
			point.height_specified = geometry[0].y != ROUTE_POINT_HEIGHT_UNSPECIFIED;
			point.edge_x = LEGACY_S16_WRAP_SUB(geometry[2].x, geometry[1].x) * 0.5;
			point.edge_y =
				point.height_specified ? ((legacy_f64)geometry[2].y - geometry[1].y) * 0.5 : 0.0;
			point.edge_z = LEGACY_S16_WRAP_SUB(geometry[2].z, geometry[1].z) * 0.5;
			point.piece = piece;
			point.piece_index = i;
			point.physical_model = trkObjectList[tile].ss_physicalModel;
			if (portals && portals[i]) {
				legacy_s16 orientation;
				extended_genghost_route_piece_frame(piece, &point.x, &point.z, &orientation);
				point.height_specified = 0;
				point.edge_x = point.edge_y = point.edge_z = 0.0;
				point.physical_model = PHYSICAL_MODEL_ROAD;
			}
			if (route.point_count != 0U) {
				const struct GENGHOST_WAYPOINT *previous = &route.points[route.point_count - 1U];
				legacy_f64 dx = point.x - previous->x, dz = point.z - previous->z;
				legacy_f64 dy = point.height_specified && previous->height_specified
									? point.y - previous->y
									: 0.0;
				legacy_f64 distance = sqrt(dx * dx + dy * dy + dz * dz);
				/* Adjacent pieces can share an endpoint. Keeping a zero-length
				 * segment only makes projection and curvature ambiguous. */
				if (distance < 0.01) {
					continue;
				}
				route.length += distance;
			}
			point.distance = route.length;
			route.points[route.point_count++] = point;
		}
	}
	if (route.point_count < 2U || route.length < 1.0) {
		free(route.pieces);
		free(route.points);
		free(route.portals);
		route_error(error, error_size, "Track route is too short to drive.");
		return -1;
	}
	route_speed_limits(&route);
	set->routes[set->count++] = route;
	*bytes += required;
	return 0;
}

/* A switch keeps a genuine prefix on one branch and joins a genuine suffix on
 * the other. Graph nodes alone do not establish that either path was touched:
 * split and merge tiles often have different node IDs for the same footprint. */
struct GENGHOST_DUALWAY {
	size_t split, merge, other, other_split, other_merge;
	legacy_u16 *sources, *targets;
	size_t source_count, target_count;
	legacy_u64 pairs, shortest, nearest;
	legacy_f64 shortest_cost, nearest_cost;
};

static legacy_int piece_overlap(legacy_int a, legacy_int b)
{
	legacy_uint aw, ah, bw, bh;
	route_piece_dimensions(a, &aw, &ah);
	route_piece_dimensions(b, &bw, &bh);
	legacy_int ax = (legacy_u8)track_route_columns[a], az = (legacy_u8)track_route_rows[a];
	legacy_int bx = (legacy_u8)track_route_columns[b], bz = (legacy_u8)track_route_rows[b];
	return ax < bx + (legacy_int)bw && bx < ax + (legacy_int)aw && az < bz + (legacy_int)bh &&
		   bz < az + (legacy_int)ah;
}

static legacy_f64 piece_distance(legacy_int a, legacy_int b)
{
	legacy_f64 ax, az, bx, bz;
	legacy_s16 orientation;
	extended_genghost_route_piece_frame(a, &ax, &az, &orientation);
	extended_genghost_route_piece_frame(b, &bx, &bz, &orientation);
	legacy_f64 dx = ax - bx, dz = az - bz;
	return sqrt(dx * dx + dz * dz);
}

/* Use a separate draw's bits for choosing a recipe. Filtering the selector
 * itself would make some source/target pairs unreachable after modulo mapping. */
legacy_u64 extended_genghost_dualway_selector(legacy_u32 gate, legacy_u64 selector)
{
	return (gate >> 2U) % 4U == 0U ? selector % 3U : selector;
}

legacy_f64 extended_genghost_route_piece_distance(const struct GENGHOST_ROUTE *route, size_t piece)
{
	for (size_t i = 0; i < route->point_count; ++i) {
		if (route->points[i].piece_index == piece) {
			return route->points[i].distance;
		}
	}
	return route->length;
}

static legacy_int dualway_build(struct GENGHOST_ROUTES *set, size_t *bytes, legacy_char *error,
								size_t error_size)
{
	for (size_t a = 0; a < set->count; ++a) {
		struct GENGHOST_ROUTE *base = &set->routes[a];
		for (size_t b = 0; b < set->count; ++b) {
			if (a == b) {
				continue;
			}
			const struct GENGHOST_ROUTE *other = &set->routes[b];
			legacy_int positions[GENGHOST_ROUTE_NODE_COUNT];
			for (size_t i = 0; i < GENGHOST_ROUTE_NODE_COUNT; ++i) {
				positions[i] = -1;
			}
			for (size_t i = 0; i + 1U < other->piece_count; ++i) {
				positions[other->pieces[i]] = (legacy_int)i;
			}
			for (size_t split = 0; split + 2U < base->piece_count; ++split) {
				legacy_int paired = positions[base->pieces[split]];
				if (paired < 0 || base->pieces[split + 1U] == other->pieces[paired + 1U]) {
					continue;
				}
				size_t merge = split + 2U, other_merge = 0U;
				for (; merge < base->piece_count; ++merge) {
					legacy_int found = base->pieces[merge] == 0 ? (legacy_int)other->piece_count - 1
																: positions[base->pieces[merge]];
					if (found > paired + 1) {
						other_merge = (size_t)found;
						break;
					}
				}
				if (merge >= base->piece_count) {
					continue;
				}
				/* Routes that differ only after this merge describe the same switch. */
				legacy_int duplicate = 0;
				for (size_t i = 0; i < base->dualway_count; ++i) {
					const struct GENGHOST_DUALWAY *old = &base->dualways[i];
					if (old->split == split && old->merge == merge &&
						old->other_merge - old->other_split == other_merge - (size_t)paired &&
						!memcmp(set->routes[old->other].pieces + old->other_split,
								other->pieces + paired,
								(other_merge - (size_t)paired) * sizeof(legacy_int))) {
						duplicate = 1;
						break;
					}
				}
				if (duplicate) {
					continue;
				}
				legacy_u16 sources[GENGHOST_ROUTE_NODE_COUNT], targets[GENGHOST_ROUTE_NODE_COUNT];
				size_t ns = 0U, nt = 0U;
				for (size_t i = split + 1U; i < merge; ++i) {
					legacy_int shared = 0;
					for (size_t j = (size_t)paired + 1U; j < other_merge; ++j) {
						if (piece_overlap(base->pieces[i], other->pieces[j])) {
							shared = 1;
							break;
						}
					}
					if (!shared) {
						sources[ns++] = (legacy_u16)i;
					}
				}
				for (size_t j = (size_t)paired + 1U; j < other_merge; ++j) {
					legacy_int shared = 0;
					for (size_t i = split + 1U; i < merge; ++i) {
						if (piece_overlap(base->pieces[i], other->pieces[j])) {
							shared = 1;
							break;
						}
					}
					if (!shared) {
						targets[nt++] = (legacy_u16)j;
					}
				}
				if (!ns || !nt) {
					continue;
				}
				size_t required = sizeof(struct GENGHOST_DUALWAY) + (ns + nt) * sizeof(legacy_u16);
				if (*bytes > GENGHOST_ROUTE_MEMORY_LIMIT - required) {
					route_error(error, error_size,
								"Dual-way alternatives exceed the 512 MiB route-memory limit.");
					return -1;
				}
				void *grown =
					realloc(base->dualways, (base->dualway_count + 1U) * sizeof(*base->dualways));
				legacy_u16 *indices = malloc((ns + nt) * sizeof(*indices));
				if (grown) {
					base->dualways = grown;
				}
				if (!grown || !indices) {
					free(indices);
					route_error(error, error_size, "Out of memory building dual-way alternatives.");
					return -1;
				}
				struct GENGHOST_DUALWAY *span = &base->dualways[base->dualway_count++];
				memset(span, 0, sizeof(*span));
				span->split = split;
				span->merge = merge;
				span->other = b;
				span->other_split = (size_t)paired;
				span->other_merge = other_merge;
				span->sources = indices;
				span->targets = indices + ns;
				memcpy(span->sources, sources, ns * sizeof(*sources));
				memcpy(span->targets, targets, nt * sizeof(*targets));
				span->source_count = ns;
				span->target_count = nt;
				span->pairs = (legacy_u64)ns * nt;
				span->shortest_cost = span->nearest_cost = DBL_MAX;
				legacy_f64 base_merge = extended_genghost_route_piece_distance(base, merge),
						   other_merge_distance =
							   extended_genghost_route_piece_distance(other, other_merge);
				legacy_f64 target_progress[GENGHOST_ROUTE_NODE_COUNT];
				for (size_t j = 0; j < nt; ++j) {
					target_progress[j] = extended_genghost_route_piece_distance(other, targets[j]);
				}
				for (size_t i = 0; i < ns; ++i) {
					legacy_f64 prefix = extended_genghost_route_piece_distance(base, sources[i]);
					for (size_t j = 0; j < nt; ++j) {
						legacy_f64 crossing =
							piece_distance(base->pieces[sources[i]], other->pieces[targets[j]]);
						legacy_f64 cost = prefix + crossing + other_merge_distance -
										  target_progress[j] - base_merge;
						legacy_u64 pair = (legacy_u64)i * nt + j;
						if (cost < span->shortest_cost) {
							span->shortest_cost = cost;
							span->shortest = pair;
						}
						/* Prefer short grass crossings that save distance; the full engine
						 * still judges speed, terrain, collisions, and deferred penalties. */
						legacy_f64 nearest_cost = crossing + fmax(0.0, cost) * 10.0;
						if (nearest_cost < span->nearest_cost) {
							span->nearest_cost = nearest_cost;
							span->nearest = pair;
						}
					}
				}
				*bytes += required;
				if (UINT64_MAX - set->dualway_pairs < span->pairs) {
					route_error(error, error_size, "Too many dual-way pairs to index.");
					return -1;
				}
				set->dualway_pairs += span->pairs;
			}
		}
	}
	return 0;
}

/* Humans often spend their speed budget on the long cross-country connector:
 * a few private departure tiles establish the chosen path, and a late private
 * arrival avoids the remaining branch. These are initial proposals only; every
 * source/target pair remains available to mutation and native simulation. */
void extended_genghost_dualway_seed_policy(const struct GENGHOST_ROUTES *set, size_t index,
										   struct GENGHOST_POLICY *policy, legacy_uint seed)
{
	if (seed < 2U || seed >= 6U) {
		return;
	}
	static const legacy_uint departures[4] = {0U, 1U, 2U, 2U};
	static const legacy_uint arrivals[4] = {2U, 1U, 1U, 0U};
	const struct GENGHOST_ROUTE *base = &set->routes[index];
	for (size_t split = 0; split + 1U < base->piece_count; ++split) {
		legacy_f64 best = DBL_MAX;
		legacy_u64 preceding = 0U, selected = 0U;
		for (size_t s = 0; s < base->dualway_count; ++s) {
			const struct GENGHOST_DUALWAY *span = &base->dualways[s];
			if (span->split != split) {
				continue;
			}
			size_t source_rank = departures[seed - 2U];
			size_t back = arrivals[seed - 2U];
			if (source_rank >= span->source_count) {
				source_rank = span->source_count - 1U;
			}
			if (back >= span->target_count) {
				back = span->target_count - 1U;
			}
			size_t target_rank = span->target_count - 1U - back;
			size_t source = span->sources[source_rank], target = span->targets[target_rank];
			const struct GENGHOST_ROUTE *other = &set->routes[span->other];
			legacy_f64 cost = extended_genghost_route_piece_distance(base, source) +
							  piece_distance(base->pieces[source], other->pieces[target]) +
							  extended_genghost_route_piece_distance(other, span->other_merge) -
							  extended_genghost_route_piece_distance(other, target) -
							  extended_genghost_route_piece_distance(base, span->merge);
			if (cost < best) {
				best = cost;
				selected =
					3U + preceding + (legacy_u64)source_rank * span->target_count + target_rank;
			}
			preceding += span->pairs;
		}
		if (selected) {
			legacy_uint segment =
				(legacy_uint)(extended_genghost_route_piece_distance(base, split) / base->length *
							  GENGHOST_POLICY_SEGMENTS);
			if (segment >= GENGHOST_POLICY_SEGMENTS) {
				segment = GENGHOST_POLICY_SEGMENTS - 1U;
			}
			policy->segment[segment].dualway_choice = selected;
		}
	}
}

void extended_genghost_route_release(struct GENGHOST_ROUTE *route)
{
	free(route->pieces);
	free(route->points);
	free(route->portals);
	for (size_t i = 0; i < route->dualway_count; ++i) {
		free(route->dualways[i].sources);
	}
	free(route->dualways);
	memset(route, 0, sizeof(*route));
}

legacy_int extended_genghost_route_policy(const struct GENGHOST_ROUTES *set, size_t index,
										  const struct GENGHOST_POLICY *policy,
										  struct GENGHOST_ROUTE *result, legacy_char *error,
										  size_t error_size)
{
	const struct GENGHOST_ROUTE *base = &set->routes[index];
	legacy_int path[GENGHOST_ROUTE_NODE_COUNT + 1U];
	legacy_u8 portals[GENGHOST_ROUTE_NODE_COUNT + 1U] = {0},
												  visited[GENGHOST_ROUTE_NODE_COUNT] = {0};
	size_t count = 0U, next = 0U, switches = 0U;
	legacy_uint confirmation_remaining = 0U;
	memset(result, 0, sizeof(*result));
	if (!base->dualway_count) {
		return 0;
	}
	legacy_int enabled = 0;
	for (size_t i = 0; i < GENGHOST_POLICY_SEGMENTS; ++i) {
		if (policy->segment[i].dualway_choice) {
			enabled = 1;
			break;
		}
	}
	if (!enabled) {
		return 0;
	}
	for (size_t split = 0; split + 1U < base->piece_count; ++split) {
		if (split < next) {
			continue;
		}
		legacy_uint segment = (legacy_uint)(extended_genghost_route_piece_distance(base, split) /
											base->length * GENGHOST_POLICY_SEGMENTS);
		if (segment >= GENGHOST_POLICY_SEGMENTS) {
			segment = GENGHOST_POLICY_SEGMENTS - 1U;
		}
		legacy_u64 choice = policy->segment[segment].dualway_choice;
		if (!choice) {
			continue;
		}
		legacy_u64 total = 0U, selected_pair = 0U;
		const struct GENGHOST_DUALWAY *selected = NULL;
		legacy_f64 best = DBL_MAX;
		for (size_t s = 0; s < base->dualway_count; ++s) {
			const struct GENGHOST_DUALWAY *span = &base->dualways[s];
			if (span->split != split) {
				continue;
			}
			if (UINT64_MAX - total < span->pairs) {
				route_error(error, error_size, "Too many dual-way choices to index.");
				return -1;
			}
			total += span->pairs;
			if (choice <= 2U) {
				legacy_f64 cost = choice == 1U ? span->shortest_cost : span->nearest_cost;
				if (cost < best) {
					best = cost;
					selected = span;
					selected_pair = choice == 1U ? span->shortest : span->nearest;
				}
			}
		}
		if (!total) {
			continue;
		}
		if (choice >= 3U) {
			legacy_u64 ordinal = (choice - 3U) % total;
			for (size_t s = 0; s < base->dualway_count; ++s) {
				const struct GENGHOST_DUALWAY *span = &base->dualways[s];
				if (span->split != split) {
					continue;
				}
				if (ordinal < span->pairs) {
					selected = span;
					selected_pair = ordinal;
					break;
				}
				ordinal -= span->pairs;
			}
		}
		if (!selected) {
			continue;
		}
		size_t source = selected->sources[selected_pair / selected->target_count];
		size_t target = selected->targets[selected_pair % selected->target_count];
		const struct GENGHOST_ROUTE *other = &set->routes[selected->other];
		for (size_t i = next; i <= source; ++i) {
			if (count >= GENGHOST_ROUTE_NODE_COUNT || visited[base->pieces[i]]) {
				goto invalid;
			}
			visited[base->pieces[i]] = 1U;
			if (confirmation_remaining) {
				portals[count] = 1U;
				--confirmation_remaining;
			}
			path[count++] = base->pieces[i];
		}
		portals[count - 1U] = 1U;
		for (size_t i = target; i < selected->other_merge; ++i) {
			if (count >= GENGHOST_ROUTE_NODE_COUNT || visited[other->pieces[i]]) {
				goto invalid;
			}
			visited[other->pieces[i]] = 1U;
			path[count] = other->pieces[i];
			portals[count++] = i == target ? 2U : i < target + 3U;
		}
		confirmation_remaining = selected->other_merge - target < 3U
									 ? 3U - (legacy_uint)(selected->other_merge - target)
									 : 0U;
		next = selected->merge;
		++switches;
	}
	if (!switches) {
		return 0;
	}
	for (size_t i = next; i + 1U < base->piece_count; ++i) {
		if (count >= GENGHOST_ROUTE_NODE_COUNT || visited[base->pieces[i]]) {
			goto invalid;
		}
		visited[base->pieces[i]] = 1U;
		if (confirmation_remaining) {
			portals[count] = 1U;
			--confirmation_remaining;
		}
		path[count++] = base->pieces[i];
	}
	if (!(extended_genghost_checkpoint_colors(path, count) & base->checkpoint_colors)) {
		goto invalid;
	}
	struct GENGHOST_ROUTES built = {0};
	size_t capacity = 0U, bytes = 0U;
	if (append_route(&built, &capacity, path, count, &bytes, portals, base->checkpoint_colors,
					 error, error_size)) {
		free(built.routes);
		return -1;
	}
	*result = built.routes[0];
	free(built.routes);
	result->switch_count = switches;
	return 1;
invalid:
	/* A nested/cyclic splice that revisits an earlier node is not a simple lap.
	 * Retain the original route; other selectors remain available. */
	return 0;
}

void extended_genghost_routes_free(struct GENGHOST_ROUTES *set)
{
	if (set == NULL) {
		return;
	}
	for (size_t i = 0; i < set->count; i++) {
		extended_genghost_route_release(&set->routes[i]);
	}
	free(set->routes);
	memset(set, 0, sizeof(*set));
}

legacy_int extended_genghost_routes_build(struct GENGHOST_ROUTES *set, legacy_char *error,
										  size_t error_size)
{
	memset(set, 0, sizeof(*set));
	route_error(error, error_size, "");
	if (track_pieces_counter <= 0 ||
		(legacy_uint)track_pieces_counter >= extended_track_route_capacity()) {
		route_error(error, error_size, "Track setup did not produce a valid route graph.");
		return -1;
	}
	size_t nodes = (size_t)track_pieces_counter;
	legacy_int *path = calloc(nodes + 1U, sizeof(*path));
	legacy_u8 *choices = calloc(nodes + 1U, 1U);
	legacy_u8 *visited = calloc(nodes, 1U);
	if (path == NULL || choices == NULL || visited == NULL) {
		free(path);
		free(choices);
		free(visited);
		route_error(error, error_size, "Out of memory while creating route traversal.");
		return -1;
	}
	for (size_t i = 0; i < nodes; i++) {
		legacy_int primary = track_primary_route_links[i];
		legacy_int alternate = track_alternate_route_links[i];
		if (primary < -1 || primary >= (legacy_int)nodes || alternate < -1 ||
			alternate >= (legacy_int)nodes) {
			free(path);
			free(choices);
			free(visited);
			route_error(error, error_size, "Track setup produced an out-of-range route link.");
			return -1;
		}
		if (alternate >= 0 && alternate != primary) {
			set->branch_count++;
		}
	}
	size_t depth = 1U, capacity = 0U, bytes = 0U;
	visited[0] = 1U;
	legacy_int result = 0;
	/* An iterative path-local DFS permits branch merges while preventing an
	 * arbitrary number of laps around internal cycles. Opposite traversals of
	 * one physical tile retain their distinct native graph node identities. */
	while (depth != 0U) {
		legacy_int node = path[depth - 1U];
		legacy_uint choice = choices[depth - 1U]++;
		if (choice >= 2U) {
			visited[node] = 0U;
			depth--;
			continue;
		}
		legacy_int next =
			choice == 0U ? track_primary_route_links[node] : track_alternate_route_links[node];
		if (next < 0 || (choice == 1U && next == track_primary_route_links[node])) {
			continue;
		}
		if (next == 0) {
			legacy_u8 colors = extended_genghost_checkpoint_colors(path, depth);
			for (legacy_u8 color = GENGHOST_CHECKPOINT_BLUE; color <= GENGHOST_CHECKPOINT_NONE;
				 color <<= 1U) {
				if (!(colors & color)) {
					continue;
				}
				if (append_route(set, &capacity, path, depth, &bytes, NULL, color, error,
								 error_size) != 0) {
					result = -1;
					break;
				}
			}
			if (result != 0) {
				break;
			}
		} else if (!visited[next]) {
			path[depth] = next;
			choices[depth] = 0U;
			visited[next] = 1U;
			depth++;
		}
	}
	free(path);
	free(choices);
	free(visited);
	if (result == 0 && set->count == 0U) {
		route_error(error, error_size,
					extended_genghost_checkpoint_colors(NULL, 0) == GENGHOST_CHECKPOINT_NONE
						? "No start-to-finish route exists in the track graph."
						: "No start-to-finish route completes all checkpoints of a present color.");
		result = -1;
	}
	if (result == 0) {
		result = dualway_build(set, &bytes, error, error_size);
	}
	if (result != 0) {
		extended_genghost_routes_free(set);
	}
	return result;
}

void extended_genghost_policy_default(struct GENGHOST_POLICY *policy)
{
	for (size_t i = 0; i < GENGHOST_POLICY_SEGMENTS; i++) {
		policy->segment[i].dualway_choice = 0U;
		policy->segment[i].speed_scale = 1.0;
		policy->segment[i].lateral_offset = 0.0;
		policy->segment[i].lookahead_scale = 1.0;
		policy->segment[i].shift_rpm_scale = 1.0;
		policy->segment[i].shortcut_skip = 0U;
		policy->segment[i].line_mode = 0U;
		policy->segment[i].stunt_mode = 0U;
		policy->segment[i].corner_scale = 1.0;
		policy->segment[i].powergear_bias = 0.5;
		policy->segment[i].slide_brake = 1.0;
	}
}

static const legacy_f64 barrel_seed_speeds[] = {1.0,  0.98, 1.04, 1.02, 0.96, 1.06,
												0.94, 1.08, 0.9,  1.1,	0.85, 1.15};

legacy_uint extended_genghost_barrel_seed_count(const struct GENGHOST_ROUTE *route)
{
	for (size_t point = 0; point < route->point_count; point++) {
		if (route->points[point].roll_ramp) {
			return sizeof(barrel_seed_speeds) / sizeof(barrel_seed_speeds[0]);
		}
	}
	return 0;
}

void extended_genghost_barrel_seed_policy(const struct GENGHOST_ROUTE *route,
										  struct GENGHOST_POLICY *policy, legacy_uint seed)
{
	extended_genghost_policy_default(policy);
	legacy_uint count = extended_genghost_barrel_seed_count(route);
	if (!count) {
		return;
	}
	for (legacy_uint segment = 0; segment < GENGHOST_POLICY_SEGMENTS; segment++) {
		policy->segment[segment].speed_scale = barrel_seed_speeds[seed % count];
	}
}

void extended_genghost_driver_reset(struct GENGHOST_DRIVER *driver)
{
	memset(driver, 0, sizeof(*driver));
}

static legacy_uint policy_segment(const struct GENGHOST_ROUTE *route, legacy_f64 distance)
{
	legacy_uint index =
		(legacy_uint)(bounded(distance / route->length, 0.0, 1.0) * GENGHOST_POLICY_SEGMENTS);
	return index < GENGHOST_POLICY_SEGMENTS ? index : GENGHOST_POLICY_SEGMENTS - 1U;
}

void extended_genghost_driver_observe(const struct GENGHOST_ROUTE *route,
									  struct GENGHOST_DRIVER *driver)
{
	if (route->point_count < 2U) {
		return;
	}
	const struct CARSTATE *car = &state.playerstate;
	legacy_f64 x = car->car_position.lx / 64.0;
	legacy_f64 y = car->car_position.ly / 64.0;
	legacy_f64 z = car->car_position.lz / 64.0;
	if (route->portals) {
		while (driver->next_portal < route->piece_count) {
			size_t n = driver->next_portal;
			legacy_int piece = route->pieces[n];
			legacy_uint width, height;
			route_piece_dimensions(piece, &width, &height);
			legacy_f64 min_x = (legacy_u8)track_route_columns[piece] * (legacy_f64)TRACK_TILE_SIZE;
			legacy_f64 max_z = (extended_track_height() - (legacy_u8)track_route_rows[piece]) *
							   (legacy_f64)TRACK_TILE_SIZE;
			if (route->portals[n] &&
				!(x >= min_x && x < min_x + width * (legacy_f64)TRACK_TILE_SIZE && z < max_z &&
				  z >= max_z - height * (legacy_f64)TRACK_TILE_SIZE)) {
				break;
			}
			++driver->next_portal;
		}
	}
	legacy_f64 best = DBL_MAX, best_progress = driver->progress, best_distance = DBL_MAX;
	size_t first = driver->waypoint > 2U ? driver->waypoint - 2U : 0U;
	size_t best_index = driver->waypoint;
	size_t checkpoint_frontier = extended_genghost_checkpoint_frontier(route);
	for (size_t i = first; i + 1U < route->point_count; i++) {
		const struct GENGHOST_WAYPOINT *a = &route->points[i], *b = &route->points[i + 1U];
		if (b->piece_index > checkpoint_frontier ||
			(route->portals && b->piece_index > driver->next_portal)) {
			break;
		}
		if (a->distance > driver->progress + 6144.0) {
			break;
		}
		legacy_f64 dx = b->x - a->x, dz = b->z - a->z;
		legacy_int use_height = a->height_specified && b->height_specified;
		legacy_f64 dy = use_height ? b->y - a->y : 0.0;
		legacy_f64 ry = use_height ? y - a->y : 0.0;
		legacy_f64 length_squared = dx * dx + dy * dy + dz * dz;
		legacy_f64 fraction =
			length_squared > 0.0
				? bounded(((x - a->x) * dx + ry * dy + (z - a->z) * dz) / length_squared, 0.0, 1.0)
				: 0.0;
		legacy_f64 px = a->x + fraction * dx, pz = a->z + fraction * dz;
		legacy_f64 py = use_height ? a->y + fraction * dy : y;
		legacy_f64 distance_squared =
			(x - px) * (x - px) + (z - pz) * (z - pz) + (y - py) * (y - py);
		legacy_f64 progress = a->distance + fraction * (b->distance - a->distance);
		legacy_f64 advance = fmax(0.0, progress - driver->progress - 150.0);
		legacy_f64 score = distance_squared + advance * advance * 0.018;
		if (progress + 500.0 < driver->progress) {
			score += 1000000.0;
		}
		if (score < best) {
			best = score;
			best_progress = progress;
			best_distance = distance_squared;
			best_index = i;
		}
	}
	if (best != DBL_MAX) {
		driver->progress = fmax(driver->progress, best_progress);
		driver->waypoint = best_index;
		driver->off_route = sqrt(best_distance);
		driver->segment = policy_segment(route, driver->progress);
	}
}

static void point_at(const struct GENGHOST_ROUTE *route, legacy_f64 distance, legacy_f64 offset,
					 struct GENGHOST_WAYPOINT *point)
{
	size_t low = 0U, high = route->point_count - 1U;
	while (low + 1U < high) {
		size_t middle = low + (high - low) / 2U;
		if (route->points[middle].distance < distance) {
			low = middle;
		} else {
			high = middle;
		}
	}
	const struct GENGHOST_WAYPOINT *a = &route->points[low], *b = &route->points[high];
	legacy_f64 fraction = bounded((distance - a->distance) / (b->distance - a->distance), 0.0, 1.0);
	*point = *a;
	point->x =
		a->x + fraction * (b->x - a->x) + offset * (a->edge_x + fraction * (b->edge_x - a->edge_x));
	point->z =
		a->z + fraction * (b->z - a->z) + offset * (a->edge_z + fraction * (b->edge_z - a->edge_z));
	point->height_specified = a->height_specified && b->height_specified;
	if (point->height_specified) {
		point->y = a->y + fraction * (b->y - a->y) +
				   offset * (a->edge_y + fraction * (b->edge_y - a->edge_y));
	}
}

/* These pieces offer flat-road alternatives. Elevated geometry and stunts
 * retain the original driving line so useful launches remain available. */
static legacy_int open_piece(const struct GENGHOST_ROUTE *route, legacy_int piece)
{
	legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
	legacy_int model = trkObjectList[tile].ss_physicalModel;
	if (extended_genghost_checkpoint_piece_required(route, piece)) {
		return 0;
	}
	return model >= PHYSICAL_MODEL_ROAD && model <= PHYSICAL_MODEL_CROSSROAD;
}

/* Penalty recognition checks the car center against the complete tile
 * footprint, including both rows/columns of multi-tile pieces. */
static void tile_portal(legacy_int piece, legacy_f64 margin, struct GENGHOST_REGION *portal)
{
	legacy_uint width, height;
	route_piece_dimensions(piece, &width, &height);
	legacy_uint column = (legacy_u8)track_route_columns[piece];
	legacy_uint row = (legacy_u8)track_route_rows[piece];
	portal->min_x = column * (legacy_f64)TRACK_TILE_SIZE + margin;
	portal->max_x = (column + width) * (legacy_f64)TRACK_TILE_SIZE - margin;
	portal->min_z = (extended_track_height() - row - height) * (legacy_f64)TRACK_TILE_SIZE + margin;
	portal->max_z = (extended_track_height() - row) * (legacy_f64)TRACK_TILE_SIZE - margin;
}

static legacy_f64 portal_cost(legacy_f64 x, legacy_f64 z, legacy_f64 ax, legacy_f64 az,
							  legacy_f64 bx, legacy_f64 bz)
{
	return sqrt((x - ax) * (x - ax) + (z - az) * (z - az)) +
		   sqrt((x - bx) * (x - bx) + (z - bz) * (z - bz));
}

/* Intersect the direct segment first. Otherwise the shortest broken line
 * meets a rectangle edge: minimizing the sum of its two distances gives
 * a weighted interpolation along that edge, clamped at its corners. */
void extended_genghost_region_crossing(const struct GENGHOST_REGION *portal, legacy_f64 ax,
									   legacy_f64 az, legacy_f64 bx, legacy_f64 bz, legacy_f64 *px,
									   legacy_f64 *pz)
{
	legacy_f64 enter = 0.0, leave = 1.0;
	legacy_f64 delta[2] = {bx - ax, bz - az}, start[2] = {ax, az};
	legacy_f64 minimum[2] = {portal->min_x, portal->min_z},
			   maximum[2] = {portal->max_x, portal->max_z};
	legacy_int crosses = 1;
	for (legacy_uint axis = 0U; axis < 2U; axis++) {
		if (delta[axis] == 0.0) {
			if (start[axis] < minimum[axis] || start[axis] > maximum[axis]) {
				crosses = 0;
			}
		} else {
			legacy_f64 a = (minimum[axis] - start[axis]) / delta[axis],
					   b = (maximum[axis] - start[axis]) / delta[axis];
			if (a > b) {
				legacy_f64 swap = a;
				a = b;
				b = swap;
			}
			enter = fmax(enter, a);
			leave = fmin(leave, b);
		}
	}
	if (crosses && enter <= leave && leave >= 0.0 && enter <= 1.0) {
		*px = ax + delta[0] * leave;
		*pz = az + delta[1] * leave;
		return;
	}
	legacy_f64 best = DBL_MAX, furthest = -1.0;
	for (legacy_uint edge = 0U; edge < 4U; edge++) {
		legacy_f64 x, z;
		if (edge < 2U) {
			x = edge ? portal->max_x : portal->min_x;
			legacy_f64 da = fabs(x - ax), db = fabs(x - bx), denominator = da + db;
			z = bounded(denominator > 0.0 ? (db * az + da * bz) / denominator : bz, portal->min_z,
						portal->max_z);
		} else {
			z = edge == 3U ? portal->max_z : portal->min_z;
			legacy_f64 da = fabs(z - az), db = fabs(z - bz), denominator = da + db;
			x = bounded(denominator > 0.0 ? (db * ax + da * bx) / denominator : bx, portal->min_x,
						portal->max_x);
		}
		legacy_f64 cost = portal_cost(x, z, ax, az, bx, bz);
		legacy_f64 distance = (x - ax) * (x - ax) + (z - az) * (z - az);
		if (cost < best - 0.000001 || (fabs(cost - best) <= 0.000001 && distance > furthest)) {
			best = cost;
			furthest = distance;
			*px = x;
			*pz = z;
		}
	}
}

static legacy_int shortcut_target(const struct GENGHOST_ROUTE *route,
								  const struct GENGHOST_DRIVER *driver, legacy_uint advance,
								  legacy_f64 speed, struct GENGHOST_WAYPOINT *target)
{
	legacy_int confirmed = state.game_player_confirmed_route;
	size_t current = 0U;
	for (; current + 1U < route->piece_count; current++) {
		if (route->pieces[current] == confirmed) {
			break;
		}
	}
	if (current + 1U >= route->piece_count) {
		return 0;
	}
	/* The finish tile must be crossed through its actual finish plane. */
	if (confirmed == 0 && driver->progress > route->length * 0.5) {
		return 0;
	}
	size_t next = current + 1U;
	if (!open_piece(route, route->pieces[current]) && confirmed != 0) {
		return 0;
	}
	/* On a simple branch the native penalty state normally confirms the
	 * third successor without charging for the two intervening pieces.
	 * Branches and finish handling can differ; simulation decides the score. */
	if (advance > 3U) {
		advance = 3U;
	}
	for (legacy_uint n = 1U; n < advance && next + 1U < route->piece_count; n++) {
		if (!open_piece(route, route->pieces[next]) ||
			!open_piece(route, route->pieces[next + 1U])) {
			break;
		}
		next++;
	}
	if (!open_piece(route, route->pieces[next])) {
		return 0;
	}
	size_t future = next + 1U;
	if (future >= route->piece_count) {
		return 0;
	}
	if (!open_piece(route, route->pieces[future])) {
		return 0;
	}
	for (legacy_uint n = 1U; n < advance && future + 1U < route->piece_count; n++) {
		if (!open_piece(route, route->pieces[future + 1U])) {
			break;
		}
		future++;
	}
	/* One input tick travels about speed*0.367 units. Leave enough inset
	 * to give discrete 20 Hz sampling a chance to register a corner touch. */
	legacy_f64 margin = bounded(40.0 + speed * 0.4, 48.0, 160.0);
	struct GENGHOST_REGION first, second;
	tile_portal(route->pieces[next], margin, &first);
	tile_portal(route->pieces[future], margin, &second);
	legacy_f64 x = state.playerstate.car_position.lx / 64.0,
			   z = state.playerstate.car_position.lz / 64.0;
	struct GENGHOST_REGION origin;
	tile_portal(route->pieces[current], 0.0, &origin);
	/* A grass crossing can be far from the painted road while still following
	 * its chosen tile corridor. Outside that corridor use normal recovery. */
	if (x < fmin(origin.min_x, first.min_x) - 512.0 ||
		x > fmax(origin.max_x, first.max_x) + 512.0 ||
		z < fmin(origin.min_z, first.min_z) - 512.0 ||
		z > fmax(origin.max_z, first.max_z) + 512.0) {
		return 0;
	}
	legacy_f64 bx = (second.min_x + second.max_x) * 0.5, bz = (second.min_z + second.max_z) * 0.5;
	legacy_f64 tx = bx, tz = bz;
	extended_genghost_region_crossing(&first, x, z, bx, bz, &tx, &tz);
	target->x = tx;
	target->z = tz;
	target->height_specified = 0;
	target->distance = driver->progress;
	for (size_t i = driver->waypoint; i < route->point_count; i++) {
		if (route->points[i].piece == route->pieces[next]) {
			target->distance = route->points[i].distance;
			break;
		}
	}
	struct GENGHOST_WAYPOINT from = *target, to = *target;
	from.x = x;
	from.z = z;
	to.x = bx;
	to.z = bz;
	legacy_f64 curvature = point_curvature(&from, target, &to);
	legacy_f64 angle = 4.0 * atan(wheelbase() * curvature) * GENGHOST_ANGLE_SCALE;
	legacy_f64 grip = (legacy_f64)simd_player.grip * 2.0 * simd_player.surface_grip[3] / 256.0;
	if (grip < 1.0) {
		grip = 1200.0;
	}
	target->speed =
		bounded(sqrt(512.0 * grip / (angle + 8.0)) * GENGHOST_CORNER_RESERVE, 30.0, 250.0);
	return 1;
}

/* Geometry proposals, never alternate physics: every resulting replay still
 * runs through native contacts, route confirmation and penalty calculation. */
static void turn_quarter(legacy_f64 x, legacy_f64 z, legacy_int angle, legacy_f64 *tx,
						 legacy_f64 *tz)
{
	switch ((angle & 1023) / 256) {
		case 1:
			*tx = z;
			*tz = -x;
			break;
		case 2:
			*tx = -x;
			*tz = -z;
			break;
		case 3:
			*tx = -z;
			*tz = x;
			break;
		default:
			*tx = x;
			*tz = z;
			break;
	}
}

/* The two columns deliberately describe rule sets rather than making up a
 * collision exploit for every obstacle. Clear geometric cuts remain useful
 * with either rule set. This catalog contains every drivable stunt model;
 * plain roads, intersections and scenery are not stunt recipes. */
struct STUNT_CATALOG_ENTRY {
	legacy_int model;
	struct GENGHOST_STUNT_RECIPE legacy, fixed;
	enum GENGHOST_STUNT_RECIPE_KIND alternate;
};
static const struct STUNT_CATALOG_ENTRY stunt_catalog[] = {
	{PHYSICAL_MODEL_CHICANE_RIGHT_LEFT,
	 {GENGHOST_RECIPE_CHORD},
	 {GENGHOST_RECIPE_CHORD},
	 GENGHOST_RECIPE_CHORD},
	{PHYSICAL_MODEL_CHICANE_LEFT_RIGHT,
	 {GENGHOST_RECIPE_CHORD},
	 {GENGHOST_RECIPE_CHORD},
	 GENGHOST_RECIPE_CHORD},
	{PHYSICAL_MODEL_HIGHWAY_ENTRANCE,
	 {GENGHOST_RECIPE_MEDIAN},
	 {GENGHOST_RECIPE_CLEAR_LANE},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_HIGHWAY,
	 {GENGHOST_RECIPE_MEDIAN},
	 {GENGHOST_RECIPE_MEDIAN},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_RAMP,
	 {GENGHOST_RECIPE_OUTSIDE},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_SOLID_RAMP,
	 {GENGHOST_RECIPE_OUTSIDE},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_ELEVATED_ROAD,
	 {GENGHOST_RECIPE_UNDERPASS},
	 {GENGHOST_RECIPE_UNDERPASS},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_ELEVATED_SPAN,
	 {GENGHOST_RECIPE_UNDERPASS},
	 {GENGHOST_RECIPE_UNDERPASS},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_SOLID_ROAD,
	 {GENGHOST_RECIPE_LOW_EDGE},
	 {GENGHOST_RECIPE_LOW_EDGE},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_ELEVATED_CORNER,
	 {GENGHOST_RECIPE_CHORD},
	 {GENGHOST_RECIPE_CHORD},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_OVERPASS,
	 {GENGHOST_RECIPE_UNDERPASS},
	 {GENGHOST_RECIPE_UNDERPASS},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_BANKED_ENTRANCE_B,
	 {GENGHOST_RECIPE_LOW_EDGE},
	 {GENGHOST_RECIPE_LOW_EDGE},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_BANKED_ENTRANCE_A,
	 {GENGHOST_RECIPE_LOW_EDGE},
	 {GENGHOST_RECIPE_LOW_EDGE},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_BANKED_ROAD,
	 {GENGHOST_RECIPE_LOW_EDGE},
	 {GENGHOST_RECIPE_LOW_EDGE},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_BANKED_CORNER,
	 {GENGHOST_RECIPE_CHORD},
	 {GENGHOST_RECIPE_CHORD},
	 GENGHOST_RECIPE_LOW_EDGE},
	{PHYSICAL_MODEL_LOOP,
	 {GENGHOST_RECIPE_GROUND_CROSS},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_TUNNEL,
	 {GENGHOST_RECIPE_FAST_PASS},
	 {GENGHOST_RECIPE_FAST_PASS},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_PIPE_ENTRANCE,
	 {GENGHOST_RECIPE_FAST_PASS},
	 {GENGHOST_RECIPE_FAST_PASS},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_PIPE,
	 {GENGHOST_RECIPE_FAST_PASS},
	 {GENGHOST_RECIPE_FAST_PASS},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_HALF_PIPE,
	 {GENGHOST_RECIPE_OUTSIDE},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_FAST_PASS},
	{PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A,
	 {GENGHOST_RECIPE_GROUND_CROSS},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_CORKSCREW_UP_DOWN_B,
	 {GENGHOST_RECIPE_GROUND_CROSS},
	 {GENGHOST_RECIPE_OUTSIDE},
	 GENGHOST_RECIPE_LAUNCH},
	{PHYSICAL_MODEL_SLALOM,
	 {GENGHOST_RECIPE_SLALOM_CENTER},
	 {GENGHOST_RECIPE_SLALOM_CENTER},
	 GENGHOST_RECIPE_OUTSIDE},
	{PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT,
	 {GENGHOST_RECIPE_CORK_CUT},
	 {GENGHOST_RECIPE_CORK_CUT},
	 GENGHOST_RECIPE_OUTSIDE},
};

static const struct STUNT_CATALOG_ENTRY *catalog_entry(legacy_int model)
{
	for (size_t i = 0; i < sizeof(stunt_catalog) / sizeof(stunt_catalog[0]); ++i) {
		if (stunt_catalog[i].model == model) {
			return &stunt_catalog[i];
		}
	}
	return NULL;
}

const struct GENGHOST_STUNT_RECIPE *extended_genghost_stunt_recipe(legacy_int model,
																   legacy_int collision_enabled)
{
	const struct STUNT_CATALOG_ENTRY *entry = catalog_entry(model);
	return entry ? (collision_enabled ? &entry->legacy : &entry->fixed) : NULL;
}

legacy_int extended_genghost_stunt_catalog_model(legacy_int model)
{
	return catalog_entry(model) != NULL;
}

static legacy_f64 car_half_width(void)
{
	legacy_f64 half = 0.0;
	for (legacy_uint point = 0; point < SIMD_COLLISION_POINT_COUNT; ++point) {
		half = fmax(half, fabs((legacy_f64)simd_player.collide_points[point].px));
	}
	for (legacy_uint wheel = 0; wheel < 4U; ++wheel) {
		half = fmax(half, fabs(simd_player.wheel_coords[wheel].x / 64.0));
	}
	return half;
}

/* Collision point zero contains body extents. Point one is a broad-phase
 * radius, not another body corner: using it makes even COUN appear wider than
 * the real 46-unit gap. Include the wheel centers in the alignment envelope. */
static legacy_f64 slalom_half_width(void)
{
	legacy_f64 half = fabs((legacy_f64)simd_player.collide_points[0].px);
	for (legacy_uint wheel = 0U; wheel < 4U; ++wheel) {
		half = fmax(half, fabs(simd_player.wheel_coords[wheel].x / 64.0));
	}
	return half;
}

legacy_int extended_genghost_slalom_center_fits(void)
{
	return slalom_half_width() < SLALOM_POLE_INNER_X - 1.0;
}

static legacy_f64 slalom_half_length(void)
{
	/* Native box: point0.x is width, point1.x is length; their y fields
	 * describe height and the broad-phase radius, respectively. */
	legacy_f64 half = fabs((legacy_f64)simd_player.collide_points[1].px);
	for (legacy_uint wheel = 0U; wheel < 4U; ++wheel) {
		half = fmax(half, fabs(simd_player.wheel_coords[wheel].z / 64.0));
	}
	return half;
}

static legacy_int slalom_center_available(legacy_int collision)
{
	/* Original collision behavior may admit a wider car as an exploit. The
	 * fixed collision proposal must fit the actual narrow center corridor. */
	return collision || extended_genghost_slalom_center_fits();
}

static legacy_f64 car_half_length(void)
{
	legacy_f64 half = 0.0;
	for (legacy_uint point = 0; point < SIMD_COLLISION_POINT_COUNT; ++point) {
		half = fmax(half, fabs((legacy_f64)simd_player.collide_points[point].py));
	}
	for (legacy_uint wheel = 0; wheel < 4U; ++wheel) {
		half = fmax(half, fabs(simd_player.wheel_coords[wheel].z / 64.0));
	}
	return half;
}

static legacy_f64 catalog_corner_speed(const struct GENGHOST_WAYPOINT *target,
									   const struct GENGHOST_WAYPOINT *after)
{
	struct GENGHOST_WAYPOINT from = *target;
	from.x = state.playerstate.car_position.lx / 64.0;
	from.z = state.playerstate.car_position.lz / 64.0;
	legacy_f64 curvature = point_curvature(&from, target, after);
	legacy_f64 angle = 4.0 * atan(wheelbase() * curvature) * GENGHOST_ANGLE_SCALE;
	legacy_f64 grip = (legacy_f64)simd_player.grip * 2.0 * simd_player.surface_grip[3] / 256.0;
	if (grip < 1.0) {
		grip = 1200.0;
	}
	return bounded(sqrt(512.0 * grip / (angle + 8.0)) * GENGHOST_CORNER_RESERVE, 35.0, 250.0);
}

/* A chord removes unnecessary steering, including the alternating chicane
 * spline. Projection is geometric, so all object rotations and reverse routes
 * use the same rule. Small lateral variations refine the entry/exit angle. */
static void catalog_chord(legacy_f64 cx, legacy_f64 cz, legacy_f64 ax, legacy_f64 az, legacy_f64 bx,
						  legacy_f64 bz, legacy_f64 lookahead, legacy_f64 offset, legacy_f64 *px,
						  legacy_f64 *pz)
{
	legacy_f64 dx = bx - ax, dz = bz - az;
	legacy_f64 length = sqrt(dx * dx + dz * dz);
	if (length < 1.0) {
		*px = bx;
		*pz = bz;
		return;
	}
	legacy_f64 along =
		bounded(((cx - ax) * dx + (cz - az) * dz) / length + lookahead, 0.0, length + 120.0);
	*px = ax + (along * dx + offset * dz) / length;
	*pz = az + (along * dz - offset * dx) / length;
}

/* Straight outside corridors include the approach, not just an offset target
 * inside a wall. If already committed inside a solid's longitudinal span,
 * leave the normal controller in charge instead of steering through its side. */
static legacy_int catalog_outside(legacy_f64 cx, legacy_f64 cz, legacy_f64 direction,
								  legacy_f64 entry, legacy_f64 exit, legacy_f64 left,
								  legacy_f64 right, legacy_f64 side, legacy_f64 half,
								  legacy_f64 lookahead, legacy_f64 *px, legacy_f64 *pz)
{
	legacy_f64 margin = half + 16.0;
	legacy_f64 boundary = side > 0.0 ? right : left;
	legacy_f64 corridor = boundary + side * margin;
	legacy_f64 longitudinal = car_half_length() + 20.0;
	legacy_f64 before = direction * entry - longitudinal;
	legacy_f64 after = direction * exit + longitudinal;
	legacy_f64 forward = direction * cz;
	if (forward >= before && forward <= after && side * (cx - boundary) < half + 8.0) {
		return 0;
	}
	*px = corridor;
	*pz = direction * fmin(forward + lookahead, after + 120.0);
	if (forward < before && side * (cx - boundary) < half + 8.0) {
		*pz = direction * fmin(direction * *pz, before);
	}
	return 1;
}

static legacy_int catalog_target(const struct GENGHOST_ROUTE *route,
								 const struct GENGHOST_DRIVER *driver,
								 const struct GENGHOST_GENE *gene, legacy_f64 lookahead,
								 legacy_int collision, size_t begin, size_t end,
								 const struct TRACKOBJECT *object, legacy_f64 ox, legacy_f64 oz,
								 legacy_f64 cx, legacy_f64 cz, legacy_f64 ax, legacy_f64 az,
								 legacy_f64 bx, legacy_f64 bz, struct GENGHOST_WAYPOINT *target,
								 legacy_f64 *protected_end)
{
	legacy_int model = route->points[begin].physical_model;
	const struct STUNT_CATALOG_ENTRY *entry = catalog_entry(model);
	if (!entry) {
		return 0;
	}
	legacy_int alternate = gene->stunt_mode == GENGHOST_STUNT_HUMAN_ALT;
	enum GENGHOST_STUNT_RECIPE_KIND kind =
		alternate ? entry->alternate : (collision ? entry->legacy.kind : entry->fixed.kind);
	legacy_f64 direction = bz >= az ? 1.0 : -1.0;
	legacy_f64 side = direction * (alternate ? -1.0 : 1.0);
	legacy_f64 half = car_half_width();
	legacy_f64 phase = bounded(gene->lateral_offset, -1.0, 1.0);
	legacy_f64 px = ax, pz = cz + direction * lookahead;
	const struct GENGHOST_WAYPOINT *first = &route->points[begin], *last = &route->points[end];
	const struct CARSTATE *car = &state.playerstate;
	legacy_int elevated =
		model == PHYSICAL_MODEL_ELEVATED_ROAD || model == PHYSICAL_MODEL_ELEVATED_SPAN ||
		model == PHYSICAL_MODEL_SOLID_ROAD || model == PHYSICAL_MODEL_ELEVATED_CORNER ||
		model == PHYSICAL_MODEL_OVERPASS;
	/* The route carries terrain-adjusted heights. An already elevated car
	 * cannot take the low underpass; keep its deck line until a real exit. */
	legacy_int on_deck =
		elevated && first->height_specified && car->car_position.ly / 64.0 > first->y - 90.0;
	if (kind == GENGHOST_RECIPE_SLALOM_CENTER && !slalom_center_available(collision)) {
		kind = GENGHOST_RECIPE_OUTSIDE;
	}
	if ((kind == GENGHOST_RECIPE_CHORD || kind == GENGHOST_RECIPE_UNDERPASS) && on_deck) {
		kind = GENGHOST_RECIPE_LOW_EDGE;
	}
	if (kind == GENGHOST_RECIPE_LOW_EDGE && model == PHYSICAL_MODEL_SOLID_ROAD && !on_deck) {
		/* A filled bridge has no ground-level underpass. Approach its outside
		 * corridor from before the entrance rather than aiming at the deck. */
		kind = GENGHOST_RECIPE_OUTSIDE;
	}
	if (kind == GENGHOST_RECIPE_SLALOM_CENTER) {
		/* Stones alternate sides but leave the physical middle open. Aim at
		 * exactly x=0: COUN has only three units of nominal body clearance.
		 * A short pursuit horizon settles lateral/yaw error before the stones;
		 * the normal long road lookahead can drift into their inner corners. */
		legacy_f64 forward = direction * cz;
		legacy_f64 before = -SLALOM_POLE_FAR_Z - slalom_half_length() - 16.0;
		legacy_f64 after = SLALOM_POLE_FAR_Z + slalom_half_length() + 16.0;
		legacy_u16 yaw = (legacy_u16)(car->car_rotate.x - object->ss_rotY);
		legacy_f64 projected = slalom_half_width() * fabs(cos_fast(yaw) / 16384.0) +
							   slalom_half_length() * fabs(sin_fast(yaw) / 16384.0);
		legacy_f64 opening = fmax(0.0, SLALOM_POLE_INNER_X - projected - 1.0);
		legacy_int unaligned =
			fabs(cx) > opening || (!collision && projected >= SLALOM_POLE_INNER_X - 1.0);
		if (unaligned && forward >= before && forward <= after &&
			car->car_sumSurfAllWheels != CAR_WHEEL_CONTACT_NONE) {
			/* Do not acquire a narrow corridor by steering through a stone's
			 * side after its entrance. A native airborne continuation is scored
			 * separately; zero contacts alone never proves height clearance. */
			return 0;
		}
		px = 0.0;
		pz = direction * fmin(forward + 150.0, after + 120.0);
		if (unaligned && forward < before) {
			pz = direction * fmin(direction * pz, before);
		}
	} else if (kind == GENGHOST_RECIPE_CHORD || kind == GENGHOST_RECIPE_UNDERPASS) {
		catalog_chord(cx, cz, ax, az, bx, bz, lookahead, phase * (alternate ? 140.0 : 55.0), &px,
					  &pz);
	} else if (kind == GENGHOST_RECIPE_OUTSIDE) {
		legacy_f64 width = 120.0, in = az, out = bz;
		if (model == PHYSICAL_MODEL_TUNNEL) {
			width = 270.0;
		} else if (model == PHYSICAL_MODEL_PIPE_ENTRANCE || model == PHYSICAL_MODEL_PIPE ||
				   model == PHYSICAL_MODEL_HALF_PIPE) {
			width = 164.0;
		} else if (model == PHYSICAL_MODEL_SLALOM) {
			width = SLALOM_POLE_OUTER_X;
			in = -direction * SLALOM_POLE_FAR_Z;
			out = direction * SLALOM_POLE_FAR_Z;
		} else if (model == PHYSICAL_MODEL_HIGHWAY || model == PHYSICAL_MODEL_HIGHWAY_ENTRANCE) {
			width = 360.0;
		} else if (model == PHYSICAL_MODEL_LOOP) {
			width = 440.0;
		} else if (model == PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT) {
			width = 150.0;
		} else if (model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A ||
				   model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_B) {
			width = 700.0;
		}
		/* Keep a clear side that the car already reached. Before entry, test
		 * the shorter approach first; the alternate can try the other side. */
		if (fabs(cx) > width + half + 8.0) {
			side = cx > 0.0 ? 1.0 : -1.0;
		} else if (fabs(cx) > 30.0 || fabs(ax) > 30.0) {
			legacy_f64 approach = fabs(cx) > 30.0 ? cx : ax;
			side = (approach > 0.0 ? 1.0 : -1.0) * (alternate ? -1.0 : 1.0);
		}
		if (!catalog_outside(cx, cz, direction, in, out, -width, width, side,
							 half + fabs(phase) * 45.0, lookahead, &px, &pz)) {
			return 0;
		}
	} else if (kind == GENGHOST_RECIPE_FAST_PASS) {
		/* The tunnel/pipe center is a straight floor, not their banking or
		 * roof. Keep the whole car inside the smaller entrance aperture. */
		px = phase * fmax(0.0, 31.0 - half - 4.0);
		legacy_f64 opening = (model == PHYSICAL_MODEL_TUNNEL ? 120.0 : 115.0) - half - 12.0;
		legacy_f64 before = direction * az - car_half_length() - 20.0;
		legacy_f64 after = direction * bz + car_half_length() + 20.0;
		if (fabs(cx) > opening && direction * cz >= before && direction * cz <= after) {
			return 0;
		}
		if (fabs(cx) > opening && direction * cz < before) {
			pz = direction * fmin(direction * pz, before);
		}
	} else if (kind == GENGHOST_RECIPE_CLEAR_LANE || kind == GENGHOST_RECIPE_MEDIAN) {
		if (fabs(ax) > 20.0) {
			side = ax > 0.0 ? 1.0 : -1.0;
		}
		legacy_f64 lane = kind == GENGHOST_RECIPE_MEDIAN ? 120.0 : 120.0 + half + 16.0;
		lane += fabs(phase) * 40.0;
		if (model == PHYSICAL_MODEL_HIGHWAY_ENTRANCE) {
			/* The median grows only in the second half. Approach it from the
			 * actual entering lane instead of cutting across its front face. */
			legacy_f64 blend = bounded((pz + 512.0) / 512.0, 0.0, 1.0);
			px = (1.0 - blend) * ax + blend * side * lane;
		} else {
			px = side * lane;
		}
	} else if (kind == GENGHOST_RECIPE_LOW_EDGE) {
		point_at(route, driver->progress + lookahead, 0.0, target);
		/* Choose the lower of the real two edges; for a flat elevated corner
		 * use its inner edge, keeping a car-width margin inside the guardrail. */
		legacy_f64 edge = sqrt(target->edge_x * target->edge_x + target->edge_z * target->edge_z);
		legacy_f64 amount = edge > half + 18.0 ? (edge - half - 18.0) / edge : 0.0;
		legacy_f64 chosen = target->edge_y > 0.0 ? -1.0 : 1.0;
		if (model == PHYSICAL_MODEL_ELEVATED_CORNER || model == PHYSICAL_MODEL_BANKED_CORNER) {
			legacy_f64 tx, tz, ex, ez;
			turn_quarter(target->x - ox, target->z - oz, -object->ss_rotY, &tx, &tz);
			turn_quarter(target->edge_x, target->edge_z, -object->ss_rotY, &ex, &ez);
			chosen =
				(tx + (legacy_f64)TRACK_TILE_SIZE) * ex + (tz + (legacy_f64)TRACK_TILE_SIZE) * ez >
						0.0
					? -1.0
					: 1.0;
		}
		amount *= bounded(0.9 + phase * 0.1, 0.6, 1.0);
		target->x += chosen * amount * target->edge_x;
		target->y += chosen * amount * target->edge_y;
		target->z += chosen * amount * target->edge_z;
		target->speed = fmin(180.0, catalog_corner_speed(target, last));
		target->distance = last->distance;
		*protected_end = last->distance;
		return 1;
	} else if (kind == GENGHOST_RECIPE_LAUNCH && elevated) {
		if (car->car_sumSurfAllWheels == CAR_WHEEL_CONTACT_NONE && end + 1U < route->point_count) {
			size_t landing = end + 1U;
			legacy_uint remaining = 1U + gene->shortcut_skip % 3U;
			for (size_t k = landing + 1U; k < route->point_count; ++k) {
				if (route->points[k].piece != route->points[landing].piece) {
					if (!remaining--) {
						break;
					}
					landing = k;
				}
			}
			*target = route->points[landing];
			target->height_specified = 0;
			*protected_end = target->distance;
		} else {
			/* A low car must not aim into the side of a solid deck. A car on
			 * its deck uses a legal edge approach before native physics releases it. */
			if (!on_deck) {
				return 0;
			}
			point_at(route, driver->progress + lookahead, bounded(0.7 + phase * 0.2, 0.4, 0.9),
					 target);
			target->distance = last->distance;
			*protected_end = last->distance;
		}
		target->speed = 250.0;
		return 1;
	} else {
		/* Reuse the previously native-tested crossing, launch and red-wall
		 * planners. Their parameter space remains available independently. */
		struct GENGHOST_GENE legacy = *gene;
		legacy.stunt_mode = kind == GENGHOST_RECIPE_CORK_CUT ? GENGHOST_STUNT_CORKSCREW_CUT
							: kind == GENGHOST_RECIPE_LAUNCH ? 4U
															 : 1U;
		return extended_genghost_stunt_target(route, driver, &legacy, lookahead, collision, target,
											  protected_end);
	}
	legacy_f64 wx, wz;
	turn_quarter(px, pz, object->ss_rotY, &wx, &wz);
	*target = *first;
	target->x = ox + wx;
	target->z = oz + wz;
	target->height_specified = 0;
	target->speed =
		kind == GENGHOST_RECIPE_SLALOM_CENTER ? 250.0 : catalog_corner_speed(target, last);
	target->distance = last->distance;
	*protected_end = last->distance;
	return 1;
}

static legacy_int tactic_model(legacy_int model, legacy_uint mode, legacy_int collision)
{
	if (mode == GENGHOST_STUNT_SLALOM_CENTER) {
		return model == PHYSICAL_MODEL_SLALOM;
	}
	if (mode == GENGHOST_STUNT_HUMAN || mode == GENGHOST_STUNT_HUMAN_ALT) {
		return extended_genghost_stunt_catalog_model(model);
	}
	if (mode == GENGHOST_STUNT_CORKSCREW_CUT) {
		return model == PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT;
	}
	if (mode == 1U) {
		return model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A ||
			   model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_B ||
			   (collision && (stunt_model(model) || model == PHYSICAL_MODEL_SLALOM));
	}
	if (mode == 2U || mode == 3U) {
		return stunt_model(model) || model == PHYSICAL_MODEL_SLALOM ||
			   model == PHYSICAL_MODEL_HIGHWAY || model == PHYSICAL_MODEL_ELEVATED_ROAD ||
			   model == PHYSICAL_MODEL_ELEVATED_SPAN || model == PHYSICAL_MODEL_BANKED_ROAD;
	}
	return mode == 4U && (stunt_model(model) || model == PHYSICAL_MODEL_RAMP ||
						  model == PHYSICAL_MODEL_SOLID_RAMP);
}

static legacy_int stunt_target_raw(const struct GENGHOST_ROUTE *route,
								   const struct GENGHOST_DRIVER *driver,
								   const struct GENGHOST_GENE *gene, legacy_f64 lookahead,
								   legacy_int collision, struct GENGHOST_WAYPOINT *target,
								   legacy_f64 *protected_end, legacy_int slalom_only)
{
	legacy_uint mode = gene->stunt_mode;
	if (!mode) {
		return 0;
	}
	size_t begin = driver->waypoint;
	while (begin && route->points[begin - 1U].piece == route->points[begin].piece) {
		--begin;
	}
	while (begin < route->point_count &&
		   route->points[begin].distance <= driver->progress + fmax(lookahead, 900.0)) {
		size_t end = begin;
		while (end + 1U < route->point_count &&
			   route->points[end + 1U].piece == route->points[begin].piece) {
			++end;
		}
		legacy_int model = route->points[begin].physical_model;
		if (end > begin && !route->points[begin].roll_ramp &&
			(!route->points[begin].tunnel_slalom || mode == GENGHOST_STUNT_HUMAN ||
			 mode == GENGHOST_STUNT_HUMAN_ALT || mode == GENGHOST_STUNT_SLALOM_CENTER) &&
			route->points[end].distance > driver->progress - 100.0 &&
			(!slalom_only || model == PHYSICAL_MODEL_SLALOM) &&
			tactic_model(model, mode, collision)) {
			const struct GENGHOST_WAYPOINT *first = &route->points[begin],
										   *last = &route->points[end];
			legacy_int piece = first->piece;
			legacy_uint tile = (legacy_u8)track_route_element_ids[piece];
			struct TRACKOBJECT oriented = trkObjectList[tile];
			const struct TRACKOBJECT *object = &oriented;
			legacy_f64 ox, oz;
			extended_genghost_route_piece_frame(piece, &ox, &oz, &oriented.ss_rotY);
			legacy_f64 cx, cz, ax, az, bx, bz;
			turn_quarter(state.playerstate.car_position.lx / 64.0 - ox,
						 state.playerstate.car_position.lz / 64.0 - oz, -object->ss_rotY, &cx, &cz);
			turn_quarter(first->x - ox, first->z - oz, -object->ss_rotY, &ax, &az);
			turn_quarter(last->x - ox, last->z - oz, -object->ss_rotY, &bx, &bz);
			legacy_f64 direction = bz >= az ? 1.0 : -1.0;
			/* Once beyond this piece's exit, do not turn back toward its special line. */
			legacy_f64 exit_progress = (cz - bz) * direction;
			if (mode == GENGHOST_STUNT_HUMAN || mode == GENGHOST_STUNT_HUMAN_ALT ||
				mode == GENGHOST_STUNT_SLALOM_CENTER) {
				legacy_f64 dx = bx - ax, dz = bz - az;
				legacy_f64 length = sqrt(dx * dx + dz * dz);
				if (length > 1.0) {
					exit_progress = ((cx - bx) * dx + (cz - bz) * dz) / length;
				}
			}
			if (exit_progress > 140.0) {
				begin = end + 1U;
				continue;
			}
			if (mode == GENGHOST_STUNT_HUMAN || mode == GENGHOST_STUNT_HUMAN_ALT ||
				mode == GENGHOST_STUNT_SLALOM_CENTER) {
				return catalog_target(route, driver, gene, lookahead, collision, begin, end, object,
									  ox, oz, cx, cz, ax, az, bx, bz, target, protected_end);
			}
			legacy_f64 px = ax,
					   pz = direction > 0.0 ? fmax(az, cz + lookahead) : fmin(az, cz - lookahead);
			legacy_int flat = 1;
			if (mode == GENGHOST_STUNT_CORKSCREW_CUT) {
				/* Enter near the road center, then pass on the driving-right of
				 * the diagonal red wall (local x=-60..60). Turning onto its rising
				 * side too early can crash; the gradual offset follows the clear
				 * approach used by human cuts. Native contacts decide clearance. */
				legacy_f64 half_width = fabs((legacy_f64)simd_player.collide_points[0].px);
				for (legacy_uint wheel = 0; wheel < 4U; ++wheel) {
					half_width = fmax(half_width, fabs(simd_player.wheel_coords[wheel].x / 64.0));
				}
				legacy_f64 clearance = 75.0 + half_width + 12.0 + gene->lateral_offset * 70.0;
				legacy_f64 phase = bounded((direction * pz + 1000.0) / 1000.0, 0.0, 1.0);
				px = direction * fmax(60.0 + half_width + 12.0, clearance) * phase;
			} else if (mode == 1U) {
				if (model == PHYSICAL_MODEL_LOOP) {
					px = direction * (30.0 + gene->lateral_offset * 100.0);
				} else if (model == PHYSICAL_MODEL_SLALOM) {
					px = 60.0 + gene->lateral_offset * 140.0;
				} else if (model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A ||
						   model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_B) {
					px = gene->lateral_offset * 150.0;
				} else {
					px = (ax + bx) * 0.5 + gene->lateral_offset * 150.0;
				}
			} else if (mode == 2U || mode == 3U) {
				legacy_f64 side = mode == 2U ? -1.0 : 1.0;
				if (model == PHYSICAL_MODEL_HIGHWAY) {
					px = side * 120.0 + gene->lateral_offset * 40.0;
				} else if (model == PHYSICAL_MODEL_LOOP) {
					px = side * 440.0 + gene->lateral_offset * 100.0;
				} else if (model == PHYSICAL_MODEL_SLALOM) {
					px = side * 220.0 + gene->lateral_offset * 100.0;
				} else {
					point_at(route, driver->progress + lookahead,
							 side * 1.0 + bounded(gene->lateral_offset, -0.6, 0.6), target);
					flat = 0;
				}
			} else {
				const struct CARSTATE *car = &state.playerstate;
				legacy_f64 base_y = first->height_specified ? first->y : 0.0;
				legacy_f64 car_y = car->car_position.ly / 64.0;
				legacy_int launched = cz * direction > 0.0 && car_y > base_y + 70.0 &&
									  car->car_sumSurfAllWheels == CAR_WHEEL_CONTACT_NONE;
				if (launched) {
					/* Flight cannot follow a loop's descending spline. Aim into later tile
					 * footprints; touching their centers in the air uses native recognition. */
					if (end + 1U >= route->point_count) {
						return 0;
					}
					size_t landing = end + 1U;
					legacy_int pieces = 0, last_piece = route->points[landing].piece;
					for (size_t k = landing + 1U; k < route->point_count; ++k) {
						if (route->points[k].piece != last_piece) {
							last_piece = route->points[k].piece;
							if (++pieces >= 1 + (legacy_int)(gene->shortcut_skip % 3U)) {
								break;
							}
							landing = k;
						}
					}
					*target = route->points[landing];
					target->height_specified = 0;
					target->speed = 250.0;
					*protected_end = target->distance;
					return 1;
				}
				legacy_f64 phase = bounded(gene->lateral_offset, -1.0, 1.0);
				if (model == PHYSICAL_MODEL_LOOP) {
					/* Human outer-edge launches hold a nearly straight heading near x=-350
					 * into the rising half. The road narrows inward as it rises, naturally
					 * releasing the car with forward pitch instead of following the crown. */
					px = -direction * (350.0 + phase * 100.0);
				} else {
					legacy_f64 side = model == PHYSICAL_MODEL_CORKSCREW_UP_DOWN_A ? -1.0 : 1.0;
					/* A descending cork has no higher launch point: follow its exit/drop
					 * instead of targeting its entry behind the car. */
					legacy_f64 offset = side * 0.9 + phase * 0.5;
					point_at(route, driver->progress + lookahead, offset, target);
					flat = 0;
				}
			}
			if (flat) {
				legacy_f64 wx, wz;
				turn_quarter(px, pz, object->ss_rotY, &wx, &wz);
				*target = *first;
				target->x = ox + wx;
				target->z = oz + wz;
				target->height_specified = 0;
			}
			target->speed = 250.0;
			target->distance = last->distance;
			*protected_end = last->distance;
			return 1;
		}
		begin = end + 1U;
	}
	return 0;
}

static legacy_int stunt_target(const struct GENGHOST_ROUTE *route,
							   const struct GENGHOST_DRIVER *driver,
							   const struct GENGHOST_GENE *gene, legacy_f64 lookahead,
							   legacy_int collision, struct GENGHOST_WAYPOINT *target,
							   legacy_f64 *protected_end, legacy_int slalom_only)
{
	legacy_int found = stunt_target_raw(route, driver, gene, lookahead, collision, target,
										protected_end, slalom_only);
	if (found && !target->height_specified) {
		/* Catalog ground cuts are expressed in the placement's support plane.
		 * Supplying its real height preserves steering in a pitched car frame. */
		extended_genghost_route_target_height(target);
	}
	return found;
}

static legacy_int barrel_owoot_landing(const struct CARSTATE *car, legacy_int receiver,
									   legacy_int past_receiver)
{
	if (car->car_reserved_wheel_state[OWOOT_SCRATCH_JUMP_SOURCE]) {
		return 0;
	}
	struct OWOOT_BOUNDS bounds;
	route_bounds((legacy_s16)receiver, &bounds);
	for (legacy_u16 wheel = 0; wheel < CARSTATE_WHEEL_COUNT; ++wheel) {
		if (car->car_surfaceWhl[wheel] < CAR_SURFACE_PAVED ||
			car->car_surfaceWhl[wheel] > CAR_SURFACE_ICE) {
			continue;
		}
		struct OWOOT_POINT contact = {0};
		extended_geometry_world_position(&car->car_wheel_contact_positions[wheel], &contact.x,
										 &contact.z);
		if (past_receiver || route_contains(&bounds, &contact)) {
			return 1;
		}
	}
	return 0;
}

/* The ramp ends at its lip. Subsequent target points describe the receiving
 * road, never invented tire support or a continuation of the banked ramp. */
static legacy_int barrel_target(const struct GENGHOST_ROUTE *route, struct GENGHOST_DRIVER *driver,
								const struct GENGHOST_GENE *gene, legacy_f64 lookahead,
								legacy_int owoot, struct GENGHOST_WAYPOINT *target,
								legacy_f64 *protected_end)
{
	const struct CARSTATE *car = &state.playerstate;
	legacy_f64 x = car->car_position.lx / 64.0, z = car->car_position.lz / 64.0;
	size_t begin = driver->barrel_waypoint && driver->barrel_waypoint <= route->point_count
					   ? driver->barrel_waypoint - 1U
					   : driver->waypoint;
	while (begin && route->points[begin - 1U].piece == route->points[begin].piece) {
		--begin;
	}
	/* Retain the launch while crossing its unsupported corridor, even if the
	 * nearest projection has already advanced onto a receiving-road segment. */
	if (begin && !route->points[begin].roll_ramp) {
		size_t previous = begin - 1U;
		while (previous && route->points[previous - 1U].piece == route->points[previous].piece) {
			--previous;
		}
		if (route->points[previous].roll_ramp) {
			begin = previous;
		}
	}
	while (begin < route->point_count &&
		   route->points[begin].distance <= driver->progress + GENGHOST_BARREL_APPROACH_DISTANCE) {
		size_t end = begin;
		while (end + 1U < route->point_count &&
			   route->points[end + 1U].piece == route->points[begin].piece) {
			++end;
		}
		const struct GENGHOST_WAYPOINT *first = &route->points[begin], *lip = &route->points[end];
		if (!first->roll_ramp || end + 1U >= route->point_count) {
			begin = end + 1U;
			continue;
		}
		const struct GENGHOST_WAYPOINT *landing = &route->points[end + 1U];
		legacy_f64 dx = lip->x - first->x, dz = lip->z - first->z;
		legacy_f64 length = sqrt(dx * dx + dz * dz);
		if (length < 1.0) {
			begin = end + 1U;
			continue;
		}
		dx /= length;
		dz /= length;
		legacy_f64 along = (x - lip->x) * dx + (z - lip->z) * dz;
		legacy_f64 landing_distance = (landing->x - lip->x) * dx + (landing->z - lip->z) * dz;
		legacy_int airborne = car->car_sumSurfAllWheels == CAR_WHEEL_CONTACT_NONE;
		/* Native OWOOT has already validated the complete roll and road contact.
		 * Resume steering at that landing even when its grade or remaining bank
		 * makes the absolute attitude differ from an upright level-road pose. */
		legacy_int settled =
			!airborne &&
			(owoot ? barrel_owoot_landing(car, landing->piece, along > landing_distance)
				   : along > landing_distance &&
						 fabs((legacy_f64)car->car_rotate.z) < ANGLE_FULL_TURN / 32.0 &&
						 fabs((legacy_f64)car->car_rotate.y) < ANGLE_FULL_TURN / 16.0);
		if (along > landing_distance + GENGHOST_BARREL_LANDING_DISTANCE || settled) {
			driver->barrel_waypoint = 0U;
			begin = end + 1U;
			continue;
		}
		driver->barrel_waypoint = begin + 1U;
		driver->barrel_active = airborne && along >= 0.0 ? 3U : along > -length ? 2U : 1U;
		if (along >= 0.0) {
			*target = *landing;
			target->x = lip->x + dx * fmax(landing_distance, along + lookahead);
			target->z = lip->z + dz * fmax(landing_distance, along + lookahead);
			target->height_specified = 0;
		} else {
			point_at(route, fmin(lip->distance, driver->progress + lookahead),
					 bounded(gene->lateral_offset, -GENGHOST_BARREL_LATERAL_LIMIT,
							 GENGHOST_BARREL_LATERAL_LIMIT),
					 target);
		}
		target->speed = GENGHOST_BARREL_APPROACH_SPEED * bounded(gene->speed_scale, 0.65, 1.5);
		*protected_end = landing->distance;
		return 1;
	}
	return 0;
}

legacy_int extended_genghost_stunt_target(const struct GENGHOST_ROUTE *route,
										  const struct GENGHOST_DRIVER *driver,
										  const struct GENGHOST_GENE *gene, legacy_f64 lookahead,
										  legacy_int collision, struct GENGHOST_WAYPOINT *target,
										  legacy_f64 *protected_end)
{
	return stunt_target(route, driver, gene, lookahead, collision, target, protected_end, 0);
}

static legacy_int protected_target(const struct GENGHOST_ROUTE *route,
								   const struct GENGHOST_DRIVER *driver, legacy_f64 lookahead,
								   legacy_f64 speed, struct GENGHOST_WAYPOINT *target)
{
	if (!route->portals || driver->next_portal >= route->piece_count) {
		return 0;
	}
	size_t n = driver->next_portal, point = 0U;
	while (point < route->point_count && route->points[point].piece_index != n) {
		++point;
	}
	if (point >= route->point_count) {
		return 0;
	}
	if (route->portals[n] != 2U && route->points[point].distance >
									   driver->progress + lookahead + (legacy_f64)TRACK_TILE_SIZE) {
		return 0;
	}
	size_t future = n + 1U;
	while (future + 1U < route->piece_count && !route->portals[future]) {
		++future;
	}
	if (future >= route->piece_count) {
		future = n;
	}
	struct GENGHOST_REGION first, second;
	legacy_f64 margin = bounded(40.0 + speed * 0.4, 48.0, 160.0);
	tile_portal(route->pieces[n], margin, &first);
	tile_portal(route->pieces[future], margin, &second);
	legacy_f64 x = state.playerstate.car_position.lx / 64.0,
			   z = state.playerstate.car_position.lz / 64.0;
	legacy_f64 bx = (second.min_x + second.max_x) * 0.5, bz = (second.min_z + second.max_z) * 0.5;
	*target = route->points[point];
	extended_genghost_region_crossing(&first, x, z, bx, bz, &target->x, &target->z);
	target->height_specified = 0;
	struct GENGHOST_WAYPOINT from = *target, to = *target;
	from.x = x;
	from.z = z;
	to.x = bx;
	to.z = bz;
	legacy_f64 angle =
		4.0 * atan(wheelbase() * point_curvature(&from, target, &to)) * GENGHOST_ANGLE_SCALE;
	legacy_f64 grip = (legacy_f64)simd_player.grip * 2.0 * simd_player.surface_grip[3] / 256.0;
	if (grip < 1.0) {
		grip = 1200.0;
	}
	target->speed =
		bounded(sqrt(512.0 * grip / (angle + 8.0)) * GENGHOST_CORNER_RESERVE, 30.0, 250.0);
	return 1;
}

legacy_int extended_genghost_powergear_kind(void)
{
	legacy_int mass = simd_player.car_mass;
	legacy_int gears = simd_player.num_gears;
	if (mass <= 0 || gears <= 0 || gears >= (legacy_int)SIMD_GEAR_RATIO_COUNT) {
		return 0;
	}
	legacy_int residue = 65536 % mass;
	if (residue == 0) {
		return 0;
	}
	if (6 * residue < mass) {
		return 1;
	}
	if (2 * residue < mass && simd_player.gear_ratios[gears] != 0U &&
		256.0 * simd_player.max_rpm / simd_player.gear_ratios[gears] >= 225.0) {
		return 2;
	}
	return 0;
}

/* A higher gear can deliberately make uphill engine force negative while
 * the rear wheels still drive. Test the actual top ratio, torque curve, drag,
 * gravity and native unsigned mass divide; no car/track name or fixed mph
 * power-gear threshold is assumed. Shifting clears the limiter, so this is
 * settled top-gear potential rather than a claim about the current tick. */
static legacy_int uphill_powergear_available(void)
{
	const struct CARSTATE *car = &state.playerstate;
	legacy_int gear = simd_player.num_gears;
	legacy_int pitch = car->car_rotate.y;
	if (car->car_sumSurfRearWheels == CAR_WHEEL_CONTACT_NONE || pitch < 12 || pitch > 192 ||
		car->car_pseudoGravity >= -12 || car->car_actual_speed < 50U * 256U ||
		simd_player.car_mass <= 0 || gear <= 0 || gear >= (legacy_int)SIMD_GEAR_RATIO_COUNT) {
		return 0;
	}
	/* The knob must physically reach each next gear. Forecast the drag and
	 * uphill speed lost while the clutch is disengaged. A force sign only at
	 * current speed can shift too early and miss the narrow boost window. */
	if (car->car_current_gear < 1 || car->car_current_gear > gear) {
		return 0;
	}
	legacy_uint ticks = 0U;
	legacy_int x = car->car_knob_x, y = car->car_knob_y;
	for (legacy_int g = car->car_current_gear + 1; g <= gear; ++g) {
		legacy_int nx = simd_player.knob_points[g].px, ny = simd_player.knob_points[g].py;
		legacy_int neutral = simd_player.knob_points[0].py;
		if (x == nx) {
			ticks += (legacy_uint)(abs(ny - y) + 5) / 6U;
		} else {
			ticks += (legacy_uint)(abs(neutral - y) + 5) / 6U +
					 (legacy_uint)(abs(nx - x) + 5) / 6U +
					 (legacy_uint)(abs(ny - neutral) + 5) / 6U;
		}
		x = nx;
		y = ny;
	}
	if (ticks > 128U) {
		return 0;
	}
	legacy_u16 coast_speed = car->car_rev_speed;
	for (legacy_uint tick = 0U; tick < ticks; ++tick) {
		legacy_int next = (legacy_int)coast_speed + car->car_pseudoGravity -
						  simd_player.aerorestable[coast_speed >> 10U];
		coast_speed = (legacy_u16)bounded(next, 0.0, 65535.0);
	}
	legacy_u16 ratio = simd_player.gear_ratios[gear];
	legacy_uint rpm = (legacy_u32)coast_speed * ratio >> 16U;
	if (rpm < (legacy_uint)simd_player.idle_rpm) {
		rpm = simd_player.idle_rpm;
	}
	if (rpm >= (legacy_uint)simd_player.max_rpm ||
		(rpm >> 7U) >= sizeof(simd_player.torque_curve)) {
		return 0;
	}
	legacy_uint torque = (legacy_u8)simd_player.torque_curve[rpm >> 7U];
	legacy_s16 force = LEGACY_S16_WRAP_ADD(
		LEGACY_S16_WRAP_SUB(car->car_pseudoGravity, simd_player.aerorestable[coast_speed >> 10U]),
		LEGACY_S16_FROM_BITS((legacy_u16)(LEGACY_U16_WRAP_MUL(ratio >> 8U, torque) >> 4U)));
	if (force >= 0) {
		return 0;
	}
	legacy_s32 product = (legacy_s32)force * 25;
	legacy_s16 original =
		LEGACY_S16_FROM_BITS((legacy_u16)((legacy_u32)product / (legacy_u16)simd_player.car_mass));
	legacy_s16 corrected = LEGACY_S16_FROM_BITS((legacy_u16)(product / simd_player.car_mass));
	return LEGACY_S16_SAR(original, 1) > 0 && LEGACY_S16_SAR(corrected, 1) < 0;
}

legacy_u8 extended_genghost_steering_key(legacy_f64 wanted)
{
	const struct CARSTATE *car = &state.playerstate;
	legacy_uint speed_index = (car->car_actual_speed >> 10U) & 252U;
	legacy_f64 best = DBL_MAX;
	legacy_u8 key = 0U;
	for (legacy_uint choice = 0U; choice < 3U; choice++) {
		if (car_steering_rate[PLAYER_CAR_INDEX] != CAR_STEERING_RATE_DEFAULT) {
			legacy_s16 predicted = player_steering_next_angle(car, (legacy_s8)choice,
															  car_steering_rate[PLAYER_CAR_INDEX]);
			legacy_f64 cost = fabs(predicted - wanted);
			if (cost < best) {
				best = cost;
				key = (legacy_u8)(choice << INPUT_STEERING_SHIFT);
			}
			continue;
		}
		legacy_int response = steerWhlRespTable_ptr[speed_index + choice];
		legacy_int angle = car->car_steeringAngle;
		if ((response > 0 && angle < -1) || (response < 0 && angle > 1)) {
			response *= 4;
		}
		if (response == 0 && car->car_actual_speed != 0U && angle != 0) {
			legacy_int maximum = steerWhlRespTable_ptr[speed_index + 1U] * 2;
			response =
				angle < 0 ? (legacy_int)fmin(-angle, maximum) : -(legacy_int)fmin(angle, maximum);
		}
		legacy_f64 maximum = framespersec == GAME_FRAME_RATE_LOW ? 160.0 : 80.0;
		legacy_f64 predicted = bounded(angle + bounded(response, -maximum, maximum), -240.0, 240.0);
		legacy_f64 cost = fabs(predicted - wanted);
		if (cost < best) {
			best = cost;
			key = choice == 1U ? INPUT_STEER_RIGHT_FLAG : choice == 2U ? INPUT_STEER_LEFT_FLAG : 0U;
		}
	}
	return key;
}

legacy_u8 extended_genghost_driver_step(const struct GENGHOST_ROUTE *route,
										const struct GENGHOST_POLICY *policy,
										struct GENGHOST_DRIVER *driver,
										legacy_int powergear_enabled, legacy_int collision_enabled,
										legacy_int owoot)
{
	extended_genghost_driver_observe(route, driver);
	driver->barrel_active = 0U;
	const struct CARSTATE *car = &state.playerstate;
	const struct GENGHOST_GENE *gene = &policy->segment[driver->segment];
	legacy_f64 speed = car->car_actual_speed / 256.0;
	legacy_f64 lookahead =
		bounded((160.0 + speed * (owoot ? 1.3 : 1.8)) * gene->lookahead_scale, 100.0, 1500.0);
	legacy_int model = route->points[driver->waypoint].physical_model;
	if (stunt_model(model)) {
		lookahead = fmin(lookahead, 260.0);
	}
	legacy_f64 target_distance = driver->progress + lookahead;
	if (!owoot && gene->line_mode == 0U && gene->shortcut_skip != 0U) {
		legacy_uint remaining = gene->shortcut_skip;
		legacy_int piece = route->points[driver->waypoint].piece;
		for (size_t i = driver->waypoint + 1U; i < route->point_count; i++) {
			if (route->points[i].piece != piece) {
				piece = route->points[i].piece;
				if (remaining-- == 0U) {
					target_distance = fmax(target_distance, route->points[i].distance + lookahead);
					break;
				}
			}
		}
	}
	struct GENGHOST_WAYPOINT target;
	point_at(route, target_distance,
			 bounded(gene->lateral_offset, owoot ? -0.8 : -5.0, owoot ? 0.8 : 5.0), &target);
	legacy_int planned_shortcut =
		!owoot && gene->line_mode != 0U &&
		shortcut_target(route, driver, gene->shortcut_skip + 1U, speed, &target);
	legacy_f64 tactic_end = 0.0;
	legacy_int road_center = owoot &&
							 (gene->stunt_mode == GENGHOST_STUNT_HUMAN ||
							  gene->stunt_mode == GENGHOST_STUNT_SLALOM_CENTER) &&
							 extended_genghost_slalom_center_fits();
	legacy_int planned_tactic =
		(!owoot || road_center) &&
		stunt_target(route, driver, gene, lookahead, road_center ? 0 : collision_enabled, &target,
					 &tactic_end, road_center);
	if (planned_tactic) {
		planned_shortcut = 0;
	}
	if (!owoot && protected_target(route, driver, lookahead, speed, &target)) {
		planned_shortcut = 1;
		planned_tactic = 0;
	}
	if (barrel_target(route, driver, gene, lookahead, owoot, &target, &tactic_end)) {
		planned_shortcut = 0;
		planned_tactic = 1;
	}
	if (extended_genghost_checkpoint_target(route, driver, lookahead, &target)) {
		planned_shortcut = 0;
		planned_tactic = 0;
	}
	/* Count only a target the controller actually uses. */
	if (planned_tactic) {
		++driver->tactic_ticks;
	}
	legacy_f64 world_x = target.x - car->car_position.lx / 64.0;
	legacy_f64 world_z = target.z - car->car_position.lz / 64.0;
	legacy_f64 world_y = target.height_specified ? target.y - car->car_position.ly / 64.0 : 0.0;
	struct VECTOR delta = {(legacy_s16)bounded(world_x, -32767.0, 32767.0),
						   (legacy_s16)bounded(world_y, -32767.0, 32767.0),
						   (legacy_s16)bounded(world_z, -32767.0, 32767.0)};
	struct VECTOR local;
	struct MATRIX *rotation = mat_rot_zxy(car->car_rotate.z, car->car_rotate.y, car->car_rotate.x,
										  MATRIX_ROTATION_ORDER_YXZ);
	mat_mul_vector(&delta, rotation, &local);
	legacy_f64 distance_squared = (legacy_f64)local.x * local.x + (legacy_f64)local.z * local.z;
	legacy_f64 wanted =
		distance_squared > 1.0
			? 4.0 * GENGHOST_ANGLE_SCALE * atan(2.0 * wheelbase() * local.x / distance_squared)
			: 0.0;
	if (local.z < -30) {
		wanted = local.x >= 0 ? 240.0 : -240.0;
	}
	wanted = bounded(wanted, -240.0, 240.0);
	if (driver->barrel_active >= 2U) {
		/* The centered ramp is straight in world space. Chasing its rising
		 * line through the banked car frame introduces unwanted yaw; retain
		 * neutral steering through contact and the unsupported roll. */
		wanted = 0.0;
	}
	legacy_u8 input =
		driver->barrel_active >= 2U ? INPUT_NONE : extended_genghost_steering_key(wanted);

	legacy_f64 target_speed = 250.0;
	/* Integrating dv/dframe against native distance/frame yields this exact
	 * units conversion for a conservative braking envelope. Aero drag only
	 * improves braking, so it need not be guessed here. */
	legacy_f64 braking = fmax(0.15, simd_player.braking_eff / 256.0) * 0.80;
	legacy_f64 braking_coefficient = 2.0 * braking / GENGHOST_MPH_TRAVEL;
	if (planned_shortcut ||
		(planned_tactic && (gene->stunt_mode == GENGHOST_STUNT_HUMAN ||
							gene->stunt_mode == GENGHOST_STUNT_HUMAN_ALT ||
							gene->stunt_mode == GENGHOST_STUNT_SLALOM_CENTER))) {
		legacy_f64 available = fmax(0.0, sqrt(world_x * world_x + world_z * world_z) - 140.0);
		legacy_f64 limit = target.speed * bounded(gene->corner_scale, 0.35, 2.5);
		target_speed = fmin(target_speed, sqrt(limit * limit + braking_coefficient * available));
	}
	legacy_int useful_pg = powergear_enabled ? extended_genghost_powergear_kind() : 0;
	legacy_int pg_feature_ahead = 0;
	for (size_t i = driver->waypoint; i < route->point_count; i++) {
		const struct GENGHOST_WAYPOINT *point = &route->points[i];
		legacy_f64 ahead = point->distance - driver->progress;
		if (ahead > 6000.0) {
			break;
		}
		if (ahead < -200.0) {
			continue;
		}
		const struct GENGHOST_GENE *future =
			&policy->segment[policy_segment(route, point->distance)];
		legacy_f64 limit = point->speed * bounded(future->speed_scale, 0.35, 2.5);
		/* Fund the real approach, not just the last 900 units of a stunt.
		 * Braking for the ordinary slalom spline can otherwise kill a native
		 * ramp jump before the center tactic becomes active. Exempt only the
		 * selected slalom points; the next corner retains its braking envelope. */
		if (point->physical_model == PHYSICAL_MODEL_SLALOM &&
			(future->stunt_mode == GENGHOST_STUNT_HUMAN ||
			 future->stunt_mode == GENGHOST_STUNT_SLALOM_CENTER) &&
			(!owoot || extended_genghost_slalom_center_fits()) &&
			slalom_center_available(collision_enabled)) {
			limit = 250.0;
		}
		if ((planned_tactic && point->distance <= tactic_end) ||
			(planned_shortcut && point->distance < target.distance &&
			 open_piece(route, point->piece))) {
			limit = 250.0;
		}
		/* Keep the first feasible seed fast enough to cross upside-down parts;
		 * later mutations can still explore much faster entries and launches. */
		if (stunt_model(point->physical_model)) {
			limit = fmax(
				limit, point->physical_model == PHYSICAL_MODEL_CORKSCREW_LEFT_RIGHT ? 70.0 : 90.0);
		}
		if (useful_pg && stunt_model(point->physical_model) && future->powergear_bias > 0.65) {
			/* A normal stunt speed cap would immediately brake away a newly
			 * triggered power gear. Aggressive PG policies test carrying the
			 * boost through the obstacle; native collision checks decide if
			 * the resulting launch or line is actually survivable. */
			limit = fmax(limit,
						 125.0 + 125.0 * bounded((future->powergear_bias - 0.65) / 0.35, 0.0, 1.0));
		}
		legacy_f64 available = fmax(0.0, ahead - 140.0);
		legacy_f64 allowed = sqrt(limit * limit + braking_coefficient * available);
		target_speed = fmin(target_speed, allowed);
		if (ahead < 1600.0 &&
			(stunt_model(point->physical_model) || point->physical_model == PHYSICAL_MODEL_RAMP ||
			 point->physical_model == PHYSICAL_MODEL_SOLID_RAMP)) {
			pg_feature_ahead = 1;
		}
	}
	if (!driver->barrel_active &&
		(local.z < -30 || (driver->off_route > 500.0 && !planned_shortcut && !planned_tactic))) {
		target_speed = fmin(target_speed, 38.0);
	}
	/* Human laps sustain controlled slides under throttle. Keep the safer
	 * brake response as a segment gene instead of forcing it on every line. */
	if (!driver->barrel_active && gene->slide_brake > 0.5 && car->car_slidingFlag &&
		fabs(wanted) > 60.0) {
		target_speed = fmin(target_speed, fmax(35.0, speed - 2.0));
	}
	if (driver->barrel_active) {
		target_speed = target.speed;
	}
	if (speed > target_speed + 1.5) {
		input |= INPUT_BRAKE_FLAG;
	} else if (speed < target_speed - 0.5 || car->car_sumSurfRearWheels == CAR_WHEEL_CONTACT_NONE) {
		input |= INPUT_ACCELERATE_FLAG;
	}

	if (car->car_transmission == TRANSMISSION_MANUAL && !car->car_changing_gear) {
		legacy_f64 shift_rpm = bounded(simd_player.upshift_rpm * gene->shift_rpm_scale,
									   simd_player.idle_rpm + 1200.0, simd_player.max_rpm - 100.0);
		/* Preserve acceleration on approach. Some cars reach power gear while
		 * still climbing: shift only when top-gear force remains negative
		 * after the clutch's predicted speed loss. Retain unloaded attempts
		 * for other ramps and stunts. */
		legacy_int seek_pg =
			useful_pg && gene->powergear_bias > 0.05 &&
			(uphill_powergear_available() ||
			 (pg_feature_ahead && car->car_sumSurfRearWheels == CAR_WHEEL_CONTACT_NONE &&
			  speed > bounded(85.0 - 65.0 * gene->powergear_bias, 20.0, 90.0)));
		if (car->car_current_gear < simd_player.num_gears &&
			(car->car_currpm >= shift_rpm || seek_pg)) {
			input |= INPUT_SHIFT_UP_FLAG;
		} else if (!seek_pg &&
				   (!useful_pg || car->car_sumSurfRearWheels != CAR_WHEEL_CONTACT_NONE) &&
				   car->car_current_gear > 1 && car->car_currpm < simd_player.downshift_rpm &&
				   car->car_currpm *
						   (legacy_f64)simd_player.gear_ratios[car->car_current_gear - 1] /
						   fmax(1.0, simd_player.gear_ratios[car->car_current_gear]) <
					   shift_rpm - 300.0) {
			input |= INPUT_SHIFT_DOWN_FLAG;
		}
	}
	return input;
}

legacy_int extended_genghost_native_cut_allowed(const struct GENGHOST_WAYPOINT *point)
{
	return !point->roll_ramp;
}
