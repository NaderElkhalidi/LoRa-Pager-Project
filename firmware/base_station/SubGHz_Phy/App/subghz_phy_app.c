/* USER CODE BEGIN Header */
/**
  * subghz_phy_app.c - ELKHALIDI pager base station (NUCLEO-WL55JC1), frequency hopping
  *
  * Time is split into 2 s frames. Every frame the base station hops to the next channel
  * of the shared hop order (hop.c, same file as the pager) and sends a beacon:
  *
  *   [0xE1]['B'][network ID lo][hi][frame number, 4 bytes, little endian][flags]
  *
  * flags bit 0 = a page is waiting. The page itself goes out 30 ms after that beacon,
  * on the same channel, and the base listens for the pager's 'D' for the rest of the
  * frame. No 'D' -> it is sent again in the next frame, on the next channel.
  *
  * Type a message in a serial terminal (ST-LINK virtual COM port, 115200 8N1) and
  * press Enter to page it:
  *
  *   > hello
  *   #3 queued (9 bytes, 165 ms on air) - goes out after the next beacon
  *   #3 sent in frame 41, ch 9 (try 1/16)
  *   #3 delivered in frame 41, ch 9 (we heard the pager at -52 dBm)
  *
  * Based on ST's SubGHz_Phy_PingPong example; only the USER CODE sections are
  * changed, so you can regenerate the project from CubeMX without losing this code.
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "platform.h"
#include "sys_app.h"
#include "subghz_phy_app.h"
#include "radio.h"

/* USER CODE BEGIN Includes */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "stm32_seq.h"
#include "stm32_timer.h"
#include "stm32_adv_trace.h"
#include "stm32_lpm.h"
#include "utilities_def.h"
#include "utilities_conf.h"   /* UTILS_ENTER_CRITICAL_SECTION */
#include "main.h"
#include "hop.h"                            /* hop order: identical file on the pager */
#include "crypto.h"                         /* AES-256-GCM: identical file on the pager */

/* ---- Packet format: a copy of pager_proto.h from the pager project ----
 * Header: [0xE1][type][ID low][ID high], then data.
 * 'P' page (base -> pager), 'D' delivered and 'R' read (pager -> base),
 * 'K' read-OK (base -> pager). Must match the pager's pager_proto.h. */
#define PROTO_MAGIC        0xE1u
#define PROTO_HDR_LEN      4u

#define PKT_PAGE           'P'
#define PKT_DELIVERED      'D'
#define PKT_READ           'R'
#define PKT_READ_OK        'K'
#define PKT_BEACON         'B'              /* base -> all, start of every frame */

#define PKT_DELIVERED_LEN  (PROTO_HDR_LEN + 2u)
#define BEACON_LEN         (PROTO_HDR_LEN + 5u)   /* header + 4 byte frame number + flags */
#define BEACON_FLAG_PAGE   0x01u            /* a page follows this beacon */

/* Write a header into buf[0..3] */
static inline void proto_put_header(uint8_t *buf, uint8_t type, uint16_t id)
{
    buf[0] = PROTO_MAGIC;
    buf[1] = type;
    buf[2] = (uint8_t)(id & 0xFFu);
    buf[3] = (uint8_t)(id >> 8);
}

/* Read the header of a received packet. Returns 0 if it is not one of ours. */
static inline int proto_get_header(const uint8_t *buf, uint16_t size,
                                   uint8_t *type, uint16_t *id)
{
    if (size < PROTO_HDR_LEN || buf[0] != PROTO_MAGIC) {
        return 0;
    }
    *type = buf[1];
    *id = (uint16_t)(buf[2] | ((uint16_t)buf[3] << 8));
    return 1;
}
/* USER CODE END Includes */

/* External variables ---------------------------------------------------------*/
/* USER CODE BEGIN EV */

/* USER CODE END EV */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* The last few pages sent, so receipts can be matched to them */
typedef struct {
  uint16_t id;                /* over-the-air message ID */
  uint32_t number;            /* #1, #2, ... as shown in the terminal */
  char     preview[21];       /* start of the text, for the "READ" line */
  bool     delivered;
  bool     read;
} sent_page_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ---- Hopping. NETWORK_SEED and the frame timing must match the pager. ---- */
#define NETWORK_SEED            0x12345678U /* picks the hop order (hop_init) */
#define NETWORK_ID              ((uint16_t)(NETWORK_SEED & 0xFFFFU))  /* sent in every beacon */
#define FRAME_MS                2000        /* one hop per frame */
#define PAGE_GAP_MS             30          /* beacon end -> page start: the pager is listening again */
#define END_GUARD_MS            100         /* nothing may still be on air this close to the next beacon */
#define SHOW_BEACONS            1           /* 1 = print a line per beacon, 0 = quiet terminal */

/* ---- LoRa link settings. The pager must use exactly the same values. ---- */
#define PAGER_TX_POWER_DBM      14          /* this board can do up to +22 dBm (RFO_HP) */
#define PAGER_BANDWIDTH         0           /* 0 = 125 kHz, 1 = 250 kHz, 2 = 500 kHz */
#define PAGER_SPREADING_FACTOR  9           /* 7..12: higher = longer range but slower */
#define PAGER_CODING_RATE       1           /* 1 = 4/5 (extra error-correction bits) */
#define PAGER_PREAMBLE_LEN      8           /* symbols sent before the data */
#define PAGER_CRC_ON            true        /* receiver throws away corrupted packets */
#define PAGER_IQ_INVERTED       false
#define PAGER_FIX_LENGTH        false       /* variable-length packets */

#define TX_TIMEOUT_MS           3000        /* give up if a send hasn't finished by then */
#define MAX_TEXT                200         /* longest message: 1.0 s on air, still fits in a frame */
#define MAX_PACKET              255

/* ---- Receipts ---- */
#define PAGE_TRIES              16          /* frames to keep trying a page. 16 = every channel once,
                                               so even a pager parked on one channel gets it.
                                               Drop to ~3 once the pager follows the hops. */
#define REPLY_DELAY_MS          50          /* pause before sending 'K', so the pager has
                                               finished sending and is listening again */
#define RECENT_PAGES            16          /* pages remembered for matching receipts */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
#define APP_TASK  (1 << CFG_SEQ_Task_SubGHz_Phy_App_Process)
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* Radio events function pointer */
static RadioEvents_t RadioEvents;

/* USER CODE BEGIN PV */
/* Typed characters are collected here (in the UART interrupt) until Enter */
static char LineBuf[MAX_TEXT];
static volatile uint16_t LineLen = 0;

/* A finished line waiting to be sent */
static char MsgBuf[MAX_TEXT];
static uint16_t MsgLen = 0;
static volatile bool MsgReady = false;

/* Frames */
static UTIL_TIMER_Object_t FrameTimer;
static volatile bool FrameEvt = false;      /* set every FRAME_MS by FrameTimer_Cb */
static uint32_t NextFrame = 0;              /* number of the next frame */
static uint32_t Frame = 0;                  /* number of the current frame */
static uint8_t  Channel = 0;                /* hop channel of the current frame */
static UTIL_TIMER_Time_t FrameStartMs;      /* when the current frame's beacon started */
static uint8_t  Beacon[BEACON_LEN];

/* Sending */
typedef enum { TX_NONE, TX_BEACON, TX_PAGE, TX_READ_OK } tx_kind_t;
static uint8_t  PagePacket[MAX_PACKET];      /* the page being sent (kept for retries) */
static uint8_t  PageLen;
static uint8_t  OkPacket[PROTO_HDR_LEN];
static bool     TxBusy = false;
static tx_kind_t TxKind = TX_NONE;
static volatile bool TxDoneEvt = false;      /* set by OnTxDone/OnTxTimeout */
static volatile bool TxTimeoutEvt = false;

static uint16_t NextId;                      /* random start, so IDs differ after a reset */
static uint32_t PageCount = 0;
static sent_page_t Recent[RECENT_PAGES];
static uint8_t  RecentNext = 0;

/* The page being delivered */
static bool     Awaiting = false;            /* a page is waiting for its 'D' */
static sent_page_t *AwaitPage;
static uint8_t  Tries;                       /* frames it has been sent in so far */
static bool     PageDue = false;             /* send it after this frame's beacon */
static volatile bool GapEvt = false;         /* PAGE_GAP_MS has passed since the beacon */
static UTIL_TIMER_Object_t GapTimer;

/* Answering 'R' with 'K' */
static bool     OkDue = false;
static volatile bool OkTimerEvt = false;
static UTIL_TIMER_Object_t ReplyTimer;

/* Encryption. crypto.c uses hcryp; on the pager CubeMX makes it, here AES_Init() does. */
CRYP_HandleTypeDef hcryp;
static uint8_t  PageText[MAX_TEXT];          /* the page's text, sealed again for every try */
static uint8_t  PageTextLen;

/* Receiving */
static uint8_t  RxBuf[MAX_PACKET];
static uint16_t RxSize;
static int16_t  RxRssi;
static int8_t   RxSnr;
static volatile bool RxPending = false;
static volatile bool RxRestart = false;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/*!
 * @brief Function to be executed on Radio Tx Done event
 */
static void OnTxDone(void);

/**
  * @brief Function to be executed on Radio Rx Done event
  * @param  payload ptr of buffer received
  * @param  size buffer size
  * @param  rssi
  * @param  LoraSnr_FskCfo
  */
static void OnRxDone(uint8_t *payload, uint16_t size, int16_t rssi, int8_t LoraSnr_FskCfo);

/**
  * @brief Function executed on Radio Tx Timeout event
  */
static void OnTxTimeout(void);

/**
  * @brief Function executed on Radio Rx Timeout event
  */
static void OnRxTimeout(void);

/**
  * @brief Function executed on Radio Rx Error event
  */
static void OnRxError(void);

/* USER CODE BEGIN PFP */
static void OnUartRx(uint8_t *rxChar, uint16_t size, uint8_t error);
static void Process(void);
static void StartFrame(void);
static void HandlePacket(void);
static void QueueNewPage(void);
static void SendPage(void);
static void SendReadOk(void);
static void StartReceiving(void);
static bool FitsInFrame(uint8_t len);
static uint32_t AirtimeMs(uint8_t len);
static void AES_Init(void);
static sent_page_t *FindPage(uint16_t id);
static void FrameTimer_Cb(void *context);
static void GapTimer_Cb(void *context);
static void ReplyTimer_Cb(void *context);
static void Term(const char *fmt, ...);
static void Notify(const char *fmt, ...);
/* USER CODE END PFP */

/* Exported functions ---------------------------------------------------------*/
void SubghzApp_Init(void)
{
  /* USER CODE BEGIN SubghzApp_Init_1 */
  Term("\r\nELKHALIDI pager base station (frequency hopping)\r\n");
  /* USER CODE END SubghzApp_Init_1 */

  /* Radio initialization */
  RadioEvents.TxDone = OnTxDone;
  RadioEvents.RxDone = OnRxDone;
  RadioEvents.TxTimeout = OnTxTimeout;
  RadioEvents.RxTimeout = OnRxTimeout;
  RadioEvents.RxError = OnRxError;

  Radio.Init(&RadioEvents);

  /* USER CODE BEGIN SubghzApp_Init_2 */
  /* Random first ID, so after a reset the pager doesn't mistake new pages
   * for repeats of old ones */
  NextId = (uint16_t)Radio.Random();

  /* Same hop order as the pager: same file, same seed */
  hop_init(NETWORK_SEED);

  /* AES block for encrypting pages */
  AES_Init();

  UTIL_TIMER_Create(&FrameTimer, FRAME_MS, UTIL_TIMER_PERIODIC, FrameTimer_Cb, NULL);
  UTIL_TIMER_Create(&GapTimer, PAGE_GAP_MS, UTIL_TIMER_ONESHOT, GapTimer_Cb, NULL);
  UTIL_TIMER_Create(&ReplyTimer, REPLY_DELAY_MS, UTIL_TIMER_ONESHOT, ReplyTimer_Cb, NULL);

  /* Same settings for sending and receiving; only the channel changes, every frame */
  Radio.SetChannel(hop_frequency(hop_channel(0)));
  Radio.SetTxConfig(MODEM_LORA, PAGER_TX_POWER_DBM, 0, PAGER_BANDWIDTH,
                    PAGER_SPREADING_FACTOR, PAGER_CODING_RATE, PAGER_PREAMBLE_LEN,
                    PAGER_FIX_LENGTH, PAGER_CRC_ON, false, 0, PAGER_IQ_INVERTED, TX_TIMEOUT_MS);
  Radio.SetRxConfig(MODEM_LORA, PAGER_BANDWIDTH, PAGER_SPREADING_FACTOR,
                    PAGER_CODING_RATE, 0, PAGER_PREAMBLE_LEN, 0, PAGER_FIX_LENGTH,
                    0, PAGER_CRC_ON, false, 0, PAGER_IQ_INVERTED, true);

  Term("%d channels, %lu.%lu-%lu.%lu MHz, %d ms frames, SF%d, %d dBm, seed 0x%08lX\r\n",
       HOP_CHANNELS,
       (unsigned long)(hop_frequency(0) / 1000000), (unsigned long)(hop_frequency(0) / 100000 % 10),
       (unsigned long)(hop_frequency(HOP_CHANNELS - 1) / 1000000),
       (unsigned long)(hop_frequency(HOP_CHANNELS - 1) / 100000 % 10),
       FRAME_MS, PAGER_SPREADING_FACTOR, PAGER_TX_POWER_DBM, (unsigned long)NETWORK_SEED);
  Term("Pages are encrypted with AES-256-GCM (%d-byte tags)\r\n", TAG_LEN);
  Term("Hop order:");
  for (uint32_t f = 0; f < HOP_CHANNELS; f++)
  {
    Term(" %u", hop_channel(f));
  }
  Term("\r\n");

  /* Everything (beacons, sending, receipts, retries) happens in Process(), in the main loop */
  UTIL_SEQ_RegTask(APP_TASK, UTIL_SEQ_RFU, Process);

  /* USART2 runs from SYSCLK, which is switched off in Stop2 mode, so typed
   * characters would be lost while the MCU slept. The Nucleo is on USB
   * power, so just never enter Stop mode (light Sleep still saves a bit). */
  UTIL_LPM_SetStopMode((1 << CFG_LPM_APPLI_Id), UTIL_LPM_DISABLE);

  /* Every character typed in the terminal arrives in OnUartRx() */
  UTIL_ADV_TRACE_StartRxProcess(OnUartRx);

  Term("Type a message and press Enter to page.\r\n> ");

  /* First beacon straight away, then one every FRAME_MS */
  UTIL_TIMER_Start(&FrameTimer);
  FrameEvt = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END SubghzApp_Init_2 */
}

/* USER CODE BEGIN EF */
/* USER CODE END EF */

/* Private functions ---------------------------------------------------------*/
static void OnTxDone(void)
{
  /* USER CODE BEGIN OnTxDone */
  TxDoneEvt = true;                         /* interrupt: just flag it, Process() does the rest */
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END OnTxDone */
}

static void OnRxDone(uint8_t *payload, uint16_t size, int16_t rssi, int8_t LoraSnr_FskCfo)
{
  /* USER CODE BEGIN OnRxDone */
  if (!RxPending)
  {
    RxSize = (size > MAX_PACKET) ? MAX_PACKET : size;
    memcpy(RxBuf, payload, RxSize);
    RxRssi = rssi;
    RxSnr = LoraSnr_FskCfo;
    RxPending = true;
  }
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END OnRxDone */
}

static void OnTxTimeout(void)
{
  /* USER CODE BEGIN OnTxTimeout */
  TxTimeoutEvt = true;
  TxDoneEvt = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END OnTxTimeout */
}

static void OnRxTimeout(void)
{
  /* USER CODE BEGIN OnRxTimeout */
  RxRestart = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END OnRxTimeout */
}

static void OnRxError(void)
{
  /* USER CODE BEGIN OnRxError */
  RxRestart = true;                         /* bad CRC/header: keep listening */
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
  /* USER CODE END OnRxError */
}

/* USER CODE BEGIN PrFD */
/* Called (in the UART interrupt) for every character typed in the terminal.
 * Collects a line and echoes it; Enter hands it to Process(). */
static void OnUartRx(uint8_t *rxChar, uint16_t size, uint8_t error)
{
  for (uint16_t i = 0; i < size; i++)
  {
    char c = (char)rxChar[i];

    if (c == '\r' || c == '\n')
    {
      if (LineLen > 0 && !MsgReady)
      {
        memcpy(MsgBuf, LineBuf, LineLen);
        MsgLen = LineLen;
        MsgReady = true;
        LineLen = 0;
        UTIL_ADV_TRACE_Send((const uint8_t *)"\r\n", 2);
        UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
      }
      else if (LineLen == 0 && c == '\r')
      {
        UTIL_ADV_TRACE_Send((const uint8_t *)"\r\n> ", 4);   /* Enter on an empty line: new prompt */
      }
      /* (Enter while the previous message is still queued: the line is kept) */
    }
    else if (c == '\b' || c == 0x7F)
    {
      if (LineLen > 0)
      {
        LineLen--;
        UTIL_ADV_TRACE_Send((const uint8_t *)"\b \b", 3);    /* rub the character out on screen */
      }
    }
    else if (c >= 32 && c <= 126 && LineLen < MAX_TEXT)
    {
      LineBuf[LineLen] = c;
      LineLen++;
      UTIL_ADV_TRACE_Send((const uint8_t *)&c, 1);           /* echo it back */
    }
  }
}

/* The main-loop task: everything that isn't an interrupt happens here */
static void Process(void)
{
  /* Frame boundary: the beacon goes first, so it leaves as close to on time as possible */
  if (FrameEvt)
  {
    FrameEvt = false;
    StartFrame();
  }

  /* A send finished: back to listening. After a flagged beacon, the page follows. */
  if (TxDoneEvt)
  {
    TxDoneEvt = false;
    TxBusy = false;
    HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_RESET);     /* blue off */
    if (TxTimeoutEvt)
    {
      TxTimeoutEvt = false;
      HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_SET);     /* red on */
      Notify("Radio send timed out\r\n");
    }
    if (TxKind == TX_BEACON && PageDue)
    {
      GapEvt = false;
      UTIL_TIMER_Start(&GapTimer);          /* the page goes out PAGE_GAP_MS from now */
    }
    TxKind = TX_NONE;
    RxRestart = true;
  }

  if (RxPending)
  {
    HandlePacket();
    RxPending = false;
  }

  /* One send at a time. Anything that wouldn't finish before the next beacon
   * waits for the next frame. */
  if (!TxBusy)
  {
    if (OkDue && OkTimerEvt && FitsInFrame(PROTO_HDR_LEN))
    {
      SendReadOk();
    }
    else if (PageDue && GapEvt)
    {
      GapEvt = false;
      PageDue = false;
      if (FitsInFrame(PageLen))
      {
        SendPage();
      }
      /* (otherwise it goes again after the next beacon, without using up a try) */
    }
    else if (MsgReady && !Awaiting)
    {
      QueueNewPage();
    }
  }

  if (RxRestart && !TxBusy)
  {
    RxRestart = false;
    StartReceiving();
  }
}

/* Start of a frame: hop to this frame's channel and send the beacon */
static void StartFrame(void)
{
  bool gave_up = false;

  FrameStartMs = UTIL_TIMER_GetCurrentTime();
  Frame = NextFrame;
  NextFrame++;
  Channel = hop_channel(Frame);

  /* A page still without its 'D': send it again in this frame, or give up */
  if (Awaiting)
  {
    if (Tries >= PAGE_TRIES)
    {
      Awaiting = false;
      gave_up = true;
    }
    else
    {
      PageDue = true;
    }
  }

  /* Beacon: [0xE1]['B'][network ID][frame number, little endian][flags] */
  proto_put_header(Beacon, PKT_BEACON, NETWORK_ID);
  Beacon[4] = (uint8_t)(Frame & 0xFFu);
  Beacon[5] = (uint8_t)((Frame >> 8) & 0xFFu);
  Beacon[6] = (uint8_t)((Frame >> 16) & 0xFFu);
  Beacon[7] = (uint8_t)((Frame >> 24) & 0xFFu);
  Beacon[8] = Awaiting ? BEACON_FLAG_PAGE : 0u;

  Radio.Standby();                          /* stop whatever the radio was doing */
  Radio.SetChannel(hop_frequency(Channel)); /* hop */
  TxBusy = true;
  TxKind = TX_BEACON;
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);       /* blue on while sending */
  Radio.Send(Beacon, BEACON_LEN);                                  /* OnTxDone() follows */

  /* Print only after the beacon has started, so the terminal never delays it */
  if (gave_up)
  {
    HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_SET);     /* red on */
    Notify("#%lu NOT delivered - no answer from the pager in %d frames\r\n",
           (unsigned long)AwaitPage->number, PAGE_TRIES);
  }
#if SHOW_BEACONS
  uint32_t f = hop_frequency(Channel);
  Notify("frame %lu  ch %2u  %lu.%lu MHz%s\r\n", (unsigned long)Frame, Channel,
         (unsigned long)(f / 1000000), (unsigned long)(f / 100000 % 10),
         Awaiting ? "  [page waiting]" : "");
#endif
}

/* A packet arrived from the pager */
static void HandlePacket(void)
{
  uint8_t  type = 0;
  uint16_t id = 0;

  if (!proto_get_header(RxBuf, RxSize, &type, &id))
  {
    return;                                 /* not ours */
  }

  sent_page_t *p = FindPage(id);

  switch (type)
  {
    case PKT_DELIVERED:
      if (Awaiting && p == AwaitPage)
      {
        Awaiting = false;                   /* stop retrying */
        PageDue = false;
      }
      if (p != NULL && !p->delivered)
      {
        p->delivered = true;
        HAL_GPIO_TogglePin(LED2_GPIO_Port, LED2_Pin);                 /* green toggles */
        HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_RESET);  /* red off */
        Notify("#%lu delivered in frame %lu, ch %u (we heard the pager at %d dBm, SNR %d dB)\r\n",
               (unsigned long)p->number, (unsigned long)Frame, Channel, RxRssi, RxSnr);
      }
      break;

    case PKT_READ:
      /* Always answer 'K', even for a repeat: our last 'K' must have been lost */
      OkDue = true;
      OkTimerEvt = false;
      proto_put_header(OkPacket, PKT_READ_OK, id);
      UTIL_TIMER_Stop(&ReplyTimer);
      UTIL_TIMER_Start(&ReplyTimer);
      if (p != NULL)
      {
        p->delivered = true;                /* (in case the 'D' was lost) */
        if (!p->read)
        {
          p->read = true;
          Notify("#%lu READ  \"%s\"\r\n", (unsigned long)p->number, p->preview);
        }
      }
      else
      {
        Notify("An older page (ID %04X) was read\r\n", id);
      }
      break;

    default:
      break;                                /* a beacon from another base station, etc. */
  }
}

/* Take the typed line and queue it: the next beacon is flagged, and the page
 * goes out right after it */
static void QueueNewPage(void)
{
  uint16_t len = MsgLen;

  /* Remember it, for matching receipts later */
  sent_page_t *p = &Recent[RecentNext];
  RecentNext = (RecentNext + 1) % RECENT_PAGES;
  memset(p, 0, sizeof *p);
  p->id = NextId++;
  p->number = ++PageCount;
  uint16_t n = (len < sizeof p->preview - 1) ? len : sizeof p->preview - 1;
  memcpy(p->preview, MsgBuf, n);
  if (len > n)
  {
    memcpy(&p->preview[n - 3], "...", 3);
  }

  /* Packet: [header][scrambled text][tag]. The text is kept as it is typed and
   * sealed in SendPage(), because every try is in a new frame and needs a new nonce. */
  proto_put_header(PagePacket, PKT_PAGE, p->id);
  memcpy(PageText, MsgBuf, len);
  PageTextLen = (uint8_t)len;
  PageLen = (uint8_t)(PROTO_HDR_LEN + len + TAG_LEN);
  MsgReady = false;                         /* MsgBuf may be refilled from now on */

  Awaiting = true;
  AwaitPage = p;
  Tries = 0;

  Notify("#%lu queued (%u bytes, encrypted, %lu ms on air) - goes out after the next beacon\r\n",
         (unsigned long)p->number, len, (unsigned long)AirtimeMs(PageLen));
}

static void SendPage(void)
{
  Tries++;

  /* Encrypt with this frame's number. The pager knows the frame from the beacon,
   * so it can build the same nonce without it being sent. */
  crypto_seal(PagePacket, Frame, PageText, PageTextLen,
              &PagePacket[PROTO_HDR_LEN], &PagePacket[PROTO_HDR_LEN + PageTextLen]);

  Radio.Standby();                          /* out of receive mode */
  TxBusy = true;
  TxKind = TX_PAGE;
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);       /* blue on while sending */
  Radio.Send(PagePacket, PageLen);                                 /* OnTxDone() follows */
  Notify("#%lu sent in frame %lu, ch %u (try %u/%d)\r\n",
         (unsigned long)AwaitPage->number, (unsigned long)Frame, Channel, Tries, PAGE_TRIES);
}

static void SendReadOk(void)
{
  OkDue = false;
  OkTimerEvt = false;
  Radio.Standby();
  TxBusy = true;
  TxKind = TX_READ_OK;
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);
  Radio.Send(OkPacket, PROTO_HDR_LEN);
}

/* Back to listening, on the current frame's channel. A send leaves the radio's
 * length setting at the size of the last packet, so put the maximum back first. */
static void StartReceiving(void)
{
  Radio.Standby();
  Radio.SetMaxPayloadLength(MODEM_LORA, MAX_PACKET);
  Radio.Rx(0);
}

/* True if a packet of this length, started now, ends END_GUARD_MS before the next beacon */
static bool FitsInFrame(uint8_t len)
{
  uint32_t elapsed = UTIL_TIMER_GetElapsedTime(FrameStartMs);
  return (elapsed + AirtimeMs(len) + END_GUARD_MS) < FRAME_MS;
}

static uint32_t AirtimeMs(uint8_t len)
{
  return Radio.TimeOnAir(MODEM_LORA, PAGER_BANDWIDTH, PAGER_SPREADING_FACTOR,
                         PAGER_CODING_RATE, PAGER_PREAMBLE_LEN, PAGER_FIX_LENGTH,
                         len, PAGER_CRC_ON);
}

/* Power up and set up the AES block. crypto.c loads the real key, nonce and
 * mode for every packet, so these are just starting values. (This ST example
 * project isn't regenerated with CubeMX, so this is done by hand.) */
static void AES_Init(void)
{
  static uint32_t no_key[8] = {0};          /* placeholder, replaced for every packet */

  __HAL_RCC_AES_CLK_ENABLE();               /* the AES block needs its clock on */
  hcryp.Instance = AES;
  hcryp.Init.DataType = CRYP_DATATYPE_8B;
  hcryp.Init.KeySize = CRYP_KEYSIZE_256B;
  hcryp.Init.pKey = no_key;
  hcryp.Init.Algorithm = CRYP_AES_ECB;
  hcryp.Init.DataWidthUnit = CRYP_DATAWIDTHUNIT_BYTE;
  hcryp.Init.HeaderWidthUnit = CRYP_HEADERWIDTHUNIT_WORD;
  hcryp.Init.KeyIVConfigSkip = CRYP_KEYIVCONFIG_ALWAYS;
  if (HAL_CRYP_Init(&hcryp) != HAL_OK)
  {
    Term("AES init failed\r\n");
  }
}

static sent_page_t *FindPage(uint16_t id)
{
  for (int i = 0; i < RECENT_PAGES; i++)
  {
    if (Recent[i].number != 0 && Recent[i].id == id)
    {
      return &Recent[i];
    }
  }
  return NULL;
}

/* Timer callbacks run in the RTC interrupt: just flag and wake the task */
static void FrameTimer_Cb(void *context)
{
  FrameEvt = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
}

static void GapTimer_Cb(void *context)
{
  GapEvt = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
}

static void ReplyTimer_Cb(void *context)
{
  OkTimerEvt = true;
  UTIL_SEQ_SetTask(APP_TASK, CFG_SEQ_Prio_0);
}

/* printf to the terminal. Works whether or not APP_LOG_ENABLED is set. */
static void Term(const char *fmt, ...)
{
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n > 0)
  {
    UTIL_ADV_TRACE_Send((const uint8_t *)buf, (uint16_t)((n < (int)sizeof buf) ? n : (int)sizeof buf - 1));
  }
}

/* Prints a status line without mangling what you are typing: wipes the
 * prompt line, prints the message, then redraws "> " and your half-typed text. */
static void Notify(const char *fmt, ...)
{
  char buf[160];
  char typed[MAX_TEXT];
  uint16_t typed_len;
  va_list ap;

  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);

  UTILS_ENTER_CRITICAL_SECTION();           /* LineBuf is written by the UART interrupt */
  typed_len = LineLen;
  memcpy(typed, LineBuf, typed_len);
  UTILS_EXIT_CRITICAL_SECTION();

  UTIL_ADV_TRACE_Send((const uint8_t *)"\r\033[K", 4);   /* carriage return + erase line */
  if (n > 0)
  {
    UTIL_ADV_TRACE_Send((const uint8_t *)buf, (uint16_t)((n < (int)sizeof buf) ? n : (int)sizeof buf - 1));
  }
  UTIL_ADV_TRACE_Send((const uint8_t *)"> ", 2);
  if (typed_len > 0)
  {
    UTIL_ADV_TRACE_Send((const uint8_t *)typed, typed_len);
  }
}

/* USER CODE END PrFD */
