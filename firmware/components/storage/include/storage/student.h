#pragma once

/* A student. The id is the STT in the class list, and it is the only
 * student identifier anywhere: faces, attendance events, the Sheet and the
 * SD greeting /mp3/<1000 + id>.mp3. */

#include <stdint.h>

#define STUDENT_ID_MAX     50
#define STUDENT_NAME_SIZE  48
#define STUDENT_CLASS_SIZE 16

typedef struct {
    uint16_t id; /* 1..STUDENT_ID_MAX */
    char name[STUDENT_NAME_SIZE];
    char class_name[STUDENT_CLASS_SIZE];
} student_t;

static inline int student_id_valid(uint16_t id)
{
    return id >= 1 && id <= STUDENT_ID_MAX;
}
