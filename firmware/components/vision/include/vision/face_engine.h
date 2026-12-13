#pragma once

/* On-device face detection and recognition (ESP-DL). Embeddings live in the
 * ESP-DL database under data_dir; face ids are 1-based in enrollment order.
 * Not thread-safe: call from one task at a time. */

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FACE_NONE,       /* no face in the frame */
    FACE_UNKNOWN,    /* a face, not enrolled */
    FACE_MATCH,
    FACE_ENROLLED,   /* face_engine_enroll succeeded */
    FACE_MULTIPLE,   /* enroll needs exactly one face */
    FACE_CAMERA_ERROR,
} face_state_t;

typedef struct {
    face_state_t state;
    int face_id;          /* for FACE_MATCH / FACE_ENROLLED */
    int similarity_milli; /* cosine similarity x 1000 for FACE_MATCH */
} face_result_t;

esp_err_t face_engine_start(const char *data_dir);

/* Captures one frame. Recognition uses the largest face. */
face_result_t face_engine_recognize(void);
face_result_t face_engine_enroll(void);

int face_engine_count(void);
esp_err_t face_engine_remove_last(void);
esp_err_t face_engine_clear(void);

#ifdef __cplusplus
}
#endif
