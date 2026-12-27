/**
 *    Name:         mesh_doc.c
 *    Description:  A model as a tool has it, in memory: what mesh_doc.h says of it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "mesh_doc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
room(void **items, int *cap, int count, size_t size)
{
	if (count < *cap) {
		return;
	}
	int next = *cap ? *cap * 2 : 16;
	void *p = realloc(*items, (size_t)next * size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	memset((char *)p + (size_t)*cap * size, 0, (size_t)(next - *cap) * size);
	*items = p;
	*cap = next;
}

void
mesh_doc_init(MeshDoc *doc, int frames, int has_normals)
{
	memset(doc, 0, sizeof(*doc));
	doc->frames = frames;
	doc->has_normals = has_normals;
}

void
mesh_doc_free(MeshDoc *doc)
{
	for (int i = 0; i < doc->material_count; i++) {
		free(doc->materials[i].name);
	}
	free(doc->materials);
	free(doc->faces);
	free(doc->v);
	free(doc->vn);
	memset(doc, 0, sizeof(*doc));
}

int
mesh_doc_vertex_add(MeshDoc *doc)
{
	room((void **)&doc->v, &doc->v_cap, doc->v_count, (size_t)doc->frames * 3 * sizeof(double));
	return doc->v_count++;
}

int
mesh_doc_normal_add(MeshDoc *doc)
{
	room((void **)&doc->vn, &doc->vn_cap, doc->vn_count, (size_t)doc->frames * 3 * sizeof(double));
	return doc->vn_count++;
}

int
mesh_doc_material_add(MeshDoc *doc, const char *name, const double *rgb, int picture)
{
	room((void **)&doc->materials, &doc->material_cap, doc->material_count, sizeof(MeshDocMaterial));
	MeshDocMaterial *material = &doc->materials[doc->material_count];
	size_t size = strlen(name) + 1;
	material->name = (char *)malloc(size);
	if (!material->name) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	memcpy(material->name, name, size);
	memcpy(material->rgb, rgb, sizeof(material->rgb));
	material->picture = picture;
	return doc->material_count++;
}

MeshDocFace *
mesh_doc_face_add(MeshDoc *doc)
{
	room((void **)&doc->faces, &doc->face_cap, doc->face_count, sizeof(MeshDocFace));
	MeshDocFace *face = &doc->faces[doc->face_count++];
	memset(face, 0, sizeof(*face));
	for (int k = 0; k < MESH_DOC_CORNERS; k++) {
		face->normals[k] = -1;
		face->light[k] = MESH_DOC_LIGHT_FULL;
	}
	face->material = -1;
	face->origin = -1;
	face->other = -1;
	face->warp = -1.0;
	return face;
}

double *
mesh_doc_v(const MeshDoc *doc, int i, int frame)
{
	return doc->v + ((size_t)i * (size_t)doc->frames + (size_t)frame) * 3;
}

double *
mesh_doc_vn(const MeshDoc *doc, int i, int frame)
{
	return doc->vn + ((size_t)i * (size_t)doc->frames + (size_t)frame) * 3;
}
