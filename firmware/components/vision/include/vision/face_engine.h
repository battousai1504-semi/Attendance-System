#pragma once

/* On-device face detection and embedding (ESP-DL). Who a face belongs to is
 * decided by storage/face_db. Call from one task at a time. */

#include "esp_err.h"
#include "storage/face_db.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t face_engine_start(void);

typedef struct {
    int faces;      /* in the frame; -1 when no usable frame was captured */
    int face_width; /* of the largest (nearest) face, in pixels */
} face_look_t;

/* Captures one frame and computes the embedding of the nearest face. With
 * several children in view the one in front counts, not those behind. */
face_look_t face_engine_look(float embedding[FACE_EMBEDDING_SIZE]);

#ifdef __cplusplus
}
#endif
