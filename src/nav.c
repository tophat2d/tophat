#include "tophat.h"
#include <umka_api.h>

#include <math.h>
#include <stdlib.h>

extern th_global *thg;

struct loc
{
	iu x, y;
};

static struct loc
vf2_to_loc(th_navmesh *m, th_vf2 p)
{
	return (struct loc){
	    .x = trunc((p.x - m->r.x) / m->s),
	    .y = trunc((p.y - m->r.y) / m->s),
	};
}

void
th_navmesh_add_quad(th_navmesh *m, th_quad *q)
{
	for (uu i = 0; i < 4; ++i) {
		struct loc l = vf2_to_loc(m, q->v[i]);
		q->v[i] = (th_vf2){.x = l.x, .y = l.y};
	}

	th_rect r = th_quad_bounding_box(*q);
	if (r.x - r.w == 0 || r.y - r.h == 0)
		return;
	if (!th_rect_to_rect(
		&r, &(th_rect){.x = 0, .y = 0, .w = m->r.w / m->s, .h = m->r.h / m->s}))
		return;

	const int dlen = umkaGetDynArrayLen(&m->d);

	th_vf2 ic = {0};
	// NOTE(~mrms): this is slow and could be implemented better with some magic,
	// but it will work for now.
	for (fu x = r.x + 0.5f; x < r.x + r.w; ++x) {
		for (fu y = r.y + 0.5f; y < r.y + r.h; ++y) {
			const uu idx = (uu)x + (uu)y * m->w;
			if (idx > dlen)
				continue;

			if (th_point_to_quad((th_vf2){.x = x, .y = y}, q, &ic))
				m->d.data[idx] = 0;
		}
	}
}

// euclidian distance
static inline fu
heuristic(struct loc p1, struct loc p2)
{
	return sqrt(pow(p2.x - p1.x, 2) + pow(p2.y - p1.y, 2));
}

struct qnode
{
	struct loc v;
	struct qnode *next;
};

static struct qnode *
push(struct qnode *q, struct loc p, fu *hcost, uu w)
{
	if (q != NULL && q->v.x == p.x && q->v.y == p.y)
		return q;

	if (q == NULL || hcost[(uu)(p.x + p.y * w)] < hcost[(uu)(q->v.x + q->v.y * w)]) {
		struct qnode *nq = malloc(sizeof(struct qnode));
		nq->next = q;
		nq->v = p;

		return nq;
	}

	q->next = push(q->next, p, hcost, w);
	return q;
}

static inline struct qnode *
pop(struct qnode *q)
{
	if (q == NULL)
		return NULL;

	struct qnode *nq = q->next;
	free(q);

	return nq;
}

static inline bool
check_bounds(th_navmesh *m, struct loc p, size_t h)
{
	return p.x >= 0 && p.y >= 0 && p.x < m->w && p.y < h;
}

th_err
th_navmesh_nav(
    th_vf2s *cameFrom, const UmkaType *cameFromType, th_navmesh *m, th_vf2 p1_, th_vf2 p2_)
{
	const struct loc movemap[] = {
	    {-1, -1}, {+0, -1}, {+1, -1}, {-1, +0}, {+1, +0}, {-1, +1}, {+0, +1}, {+1, +1}};
	const size_t msiz = umkaGetDynArrayLen((void *)&m->d);
	const size_t mh = msiz / m->w;

	umkaMakeDynArray(thg->umka, cameFrom, cameFromType, msiz);

	for (int i = 0; i < msiz; ++i) {
		cameFrom->data[i].x = -1;
		cameFrom->data[i].y = -1;
	}

	struct loc p1 = vf2_to_loc(m, p1_);
	struct loc p2 = vf2_to_loc(m, p2_);

	if (!check_bounds(m, p1, mh) || !check_bounds(m, p2, mh))
		return th_err_out_of_bounds;

	struct qnode *q = push(NULL, p1, NULL, 0);

	fu *cost = calloc(sizeof(fu), msiz);
	for (int i = 0; i < msiz; ++i) {
		cost[i] = -1;
	}
	cost[(uu)(p1.x + p1.y * m->w)] = 0;

	fu *hcost = calloc(sizeof(fu), msiz);
	hcost[(uu)(p1.x + p1.y * m->w)] = heuristic(p1, p2);

	while (q) {
		struct loc p = q->v;

		if (p.x == p2.x && p.y == p2.y)
			break;

		q = pop(q);
		for (int i = 0; i < 8; ++i) {
			struct loc nb = p;
			nb.x -= movemap[i].x;
			nb.y -= movemap[i].y;
			const uu idx = nb.x + nb.y * m->w;

			// skip out of bounds fields
			if (!check_bounds(m, nb, mh))
				continue;

			// skip inacessible fields
			if (!m->d.data[(uu)(nb.x + nb.y * m->w)])
				continue;

			fu c = cost[(uu)(p.x + p.y * m->w)] + heuristic(p, nb);
			if (cost[idx] < c && cost[idx] != -1)
				continue;

			cost[idx] = c;
			hcost[idx] = c + heuristic(nb, p2);
			if (cameFrom->data[idx].x < 0)
				q = push(q, nb, hcost, m->w);
			// Return the positions as vf2, so there doesn't need to be a loc type in
			// Umka side.
			cameFrom->data[idx] = (th_vf2){{p.x, p.y}};
		}
	}

	while (q)
		q = pop(q);

	free(hcost);
	free(cost);

	return 0;
}

void
th_nav_init(void)
{
}
