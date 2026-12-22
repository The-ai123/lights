#include "audio_input.h"
#include "config.h"
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

_Static_assert(MIC_PIN >= 26 && MIC_PIN <= 28, "MIC_PIN must be GP26, GP27 or GP28");
static uint16_t capture[2][AUDIO_FFT_SIZE];
static uint16_t pending_samples[AUDIO_FFT_SIZE];
static int channels[2];
static volatile bool pending;
static volatile uint32_t pending_ms, dropped_frames;
static bool initialized;

static void audio_dma_irq(void)
{
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t mask = 1u << channels[i];
        if (!(dma_hw->ints0 & mask)) continue;
        dma_hw->ints0 = mask;
        // The other DMA channel is already sampling. Copy the finished frame
        // before rearming this buffer; keep FFT and floating point out of IRQs.
        if (pending) ++dropped_frames;
        memcpy(pending_samples, capture[i], sizeof(pending_samples));
        pending_ms = to_ms_since_boot(get_absolute_time());
        pending = true;
        dma_channel_set_write_addr(channels[i], capture[i], false);
        dma_channel_set_trans_count(channels[i], AUDIO_FFT_SIZE, false);
    }
}

void audio_input_init(void)
{
    if (initialized) return;
    adc_init();
    adc_gpio_init(MIC_PIN);
    adc_select_input(MIC_PIN - 26);
    adc_set_round_robin(0);
    adc_set_clkdiv((float)clock_get_hz(clk_adc) / AUDIO_SAMPLE_RATE - 1.0f);
    adc_fifo_setup(true, true, 1, false, false);
    for (unsigned i = 0; i < 2; ++i) channels[i] = dma_claim_unused_channel(true);
    irq_set_exclusive_handler(DMA_IRQ_0, audio_dma_irq);
    initialized = true;
}

void audio_input_start(void)
{
    audio_input_init();
    adc_run(false);
    // Mode 5 temporarily uses the same ADC for polled analog measurements.
    // Restore channel, FIFO and rate even when init() has already run.
    adc_select_input(MIC_PIN - 26);
    adc_set_round_robin(0);
    adc_set_clkdiv((float)clock_get_hz(clk_adc) / AUDIO_SAMPLE_RATE - 1.0f);
    adc_fifo_setup(true, true, 1, false, false);
    adc_fifo_drain();
    pending = false;
    dropped_frames = 0;
    uint32_t mask = (1u << channels[0]) | (1u << channels[1]);
    dma_hw->ints0 = mask;
    for (unsigned i = 0; i < 2; ++i) {
        dma_channel_config config = dma_channel_get_default_config(channels[i]);
        channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
        channel_config_set_read_increment(&config, false);
        channel_config_set_write_increment(&config, true);
        channel_config_set_dreq(&config, DREQ_ADC);
        channel_config_set_chain_to(&config, channels[1 - i]);
        dma_channel_configure(channels[i], &config, capture[i], &adc_hw->fifo,
                              AUDIO_FFT_SIZE, false);
        dma_channel_set_irq0_enabled(channels[i], true);
    }
    irq_set_enabled(DMA_IRQ_0, true);
    dma_start_channel_mask(1u << channels[0]);
    adc_run(true);
}

void audio_input_stop(void)
{
    if (!initialized) return;
    adc_run(false);
    irq_set_enabled(DMA_IRQ_0, false);
    for (unsigned i = 0; i < 2; ++i) dma_channel_set_irq0_enabled(channels[i], false);
    // Break both chains before aborting either channel, so an in-flight
    // completion cannot restart a channel that has already been aborted.
    for (unsigned i = 0; i < 2; ++i) {
        hw_write_masked(&dma_channel_hw_addr(channels[i])->ctrl_trig,
                        (uint32_t)channels[i] << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB,
                        DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS);
    }
    for (unsigned i = 0; i < 2; ++i) dma_channel_abort(channels[i]);
    dma_hw->ints0 = (1u << channels[0]) | (1u << channels[1]);
    adc_fifo_drain();
    pending = false;
}

bool audio_input_read(uint16_t *samples, uint32_t *captured_ms)
{
    // DMA continues into capture buffers while the short snapshot copy runs.
    uint32_t interrupts = save_and_disable_interrupts();
    bool available = pending;
    if (available) {
        memcpy(samples, pending_samples, sizeof(pending_samples));
        *captured_ms = pending_ms;
        pending = false;
    }
    restore_interrupts(interrupts);
    return available;
}

uint32_t audio_input_dropped_frames(void)
{
    return dropped_frames;
}
