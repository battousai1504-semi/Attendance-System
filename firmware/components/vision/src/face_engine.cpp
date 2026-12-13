#include <algorithm>
#include <cstring>
#include <list>

#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "human_face_detect.hpp"
#include "human_face_recognition.hpp"
#include "img_converters.h"

#include "vision/face_engine.h"

static const char *TAG = "face";
static constexpr int CAPTURE_ATTEMPTS = 3;

static HumanFaceDetect *s_detector;
static HumanFaceFeat *s_features;
static uint8_t *s_pixels; /* RGB565 scratch, grown once to the frame size */
static size_t s_pixels_size;

namespace {

/* A decoded frame. The camera buffer is returned when it goes out of scope. */
class Frame {
public:
    ~Frame()
    {
        if (buffer_ != nullptr) esp_camera_fb_return(buffer_);
    }
    Frame() = default;
    Frame(const Frame &) = delete;
    Frame &operator=(const Frame &) = delete;

    bool capture()
    {
        for (int attempt = 1; attempt <= CAPTURE_ATTEMPTS; attempt++) {
            buffer_ = esp_camera_fb_get();
            if (buffer_ != nullptr && decode()) return true;
            if (buffer_ != nullptr) {
                ESP_LOGW(TAG, "Bad frame (%u bytes), attempt %d/%d",
                         (unsigned)buffer_->len, attempt, CAPTURE_ATTEMPTS);
                esp_camera_fb_return(buffer_);
                buffer_ = nullptr;
            }
            vTaskDelay(pdMS_TO_TICKS(30));
        }
        return false;
    }

    dl::image::img_t image() const
    {
        return {.data = s_pixels,
                .width = (uint16_t)buffer_->width,
                .height = (uint16_t)buffer_->height,
                .pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565LE};
    }

private:
    bool decode()
    {
        if (buffer_->format != PIXFORMAT_JPEG || !has_jpeg_markers()) return false;
        const size_t needed = (size_t)buffer_->width * buffer_->height * 2;
        if (s_pixels_size < needed) {
            heap_caps_free(s_pixels);
            s_pixels = (uint8_t *)heap_caps_malloc(needed, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            s_pixels_size = s_pixels == nullptr ? 0 : needed;
        }
        return s_pixels != nullptr &&
               jpg2rgb565(buffer_->buf, buffer_->len, s_pixels, JPEG_IMAGE_SCALE_0);
    }

    /* The sensor may append padding after the end marker. */
    bool has_jpeg_markers() const
    {
        const uint8_t *data = buffer_->buf;
        const size_t length = buffer_->len;
        if (length < 4 || data[0] != 0xff || data[1] != 0xd8) return false;
        const size_t first = length > 32 ? length - 32 : 2;
        for (size_t i = length - 1; i > first; i--) {
            if (data[i - 1] == 0xff && data[i] == 0xd9) return true;
        }
        return false;
    }

    camera_fb_t *buffer_ = nullptr;
};

} // namespace

extern "C" esp_err_t face_engine_start(void)
{
    if (s_features != nullptr) return ESP_ERR_INVALID_STATE;
    s_detector = new HumanFaceDetect(HumanFaceDetect::MSRMNP_S8_V1, false);
    s_features = new HumanFaceFeat(HumanFaceFeat::MFN_S8_V1, false);
    if (s_features->get_feat_len() != FACE_EMBEDDING_SIZE) {
        ESP_LOGE(TAG, "Model produces %d values, face store expects %d",
                 s_features->get_feat_len(), FACE_EMBEDDING_SIZE);
        return ESP_ERR_INVALID_SIZE;
    }
    ESP_LOGI(TAG, "Ready");
    return ESP_OK;
}

extern "C" face_look_t face_engine_look(float embedding[FACE_EMBEDDING_SIZE])
{
    Frame frame;
    if (s_features == nullptr || !frame.capture()) return {.faces = -1, .face_width = 0};
    const dl::image::img_t image = frame.image();
    const std::list<dl::detect::result_t> &faces = s_detector->run(image);
    if (faces.empty()) return {.faces = 0, .face_width = 0};
    const auto nearest = std::max_element(
        faces.begin(), faces.end(),
        [](const dl::detect::result_t &a, const dl::detect::result_t &b) {
            return a.box_area() < b.box_area();
        });
    dl::TensorBase *features = s_features->run(image, nearest->keypoint);
    std::memcpy(embedding, features->data, FACE_EMBEDDING_SIZE * sizeof(float));
    return {.faces = (int)faces.size(), .face_width = nearest->box[2] - nearest->box[0]};
}
