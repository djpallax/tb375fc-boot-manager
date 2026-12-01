// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Base.h>
#include <Library/IoLib.h>
#include <Library/SerialPortLib.h>

#if TB375FC_QEMU
#define UART_DATA    0x09000000
#define UART_STATUS  0x09000018
#define TX_READY     0
#define TX_MASK      BIT5
#else
// LK's UART0, left at its inherited clock, pin mux and baud rate.
#define UART_DATA    0x11001000
#define UART_IER     0x11001004
#define UART_LCR     0x1100100C
#define UART_MCR     0x11001010
#define UART_STATUS  0x11001014
#define UART_DMA_EN  0x1100104C
#define TX_READY     BIT5
#define TX_MASK      BIT5
#endif

#if TB375FC_UART_LOOPBACK
RETURN_STATUS
Uart0Loopback (VOID)
{
  STATIC CONST UINT8 Pattern[] = { 0x55, 0xAA, 0x7E };
  UINT32 ModemControl, LineStatus;
  UINTN Index, Attempt;
  RETURN_STATUS Status = RETURN_SUCCESS;

  // The 8250 bank must be in normal mode, idle, and without a DMA client.
  LineStatus = MmioRead32 (UART_STATUS);
  ModemControl = MmioRead32 (UART_MCR);
  if (LineStatus == MAX_UINT32 || (LineStatus & (BIT6 | BIT5 | 0x1F)) != (BIT6 | BIT5) ||
      (MmioRead32 (UART_LCR) & (BIT7 | BIT6 | BIT1 | BIT0)) != (BIT1 | BIT0) ||
      (ModemControl & BIT4) != 0 || MmioRead32 (UART_IER) != 0 ||
      (MmioRead32 (UART_DMA_EN) & 7) != 0) {
    return RETURN_NOT_READY;
  }

  MmioWrite32 (UART_MCR, ModemControl | BIT4);
  if ((MmioRead32 (UART_MCR) & BIT4) == 0) {
    Status = RETURN_DEVICE_ERROR;
  }
  for (Index = 0; Status == RETURN_SUCCESS && Index < ARRAY_SIZE (Pattern); Index++) {
    MmioWrite32 (UART_DATA, Pattern[Index]);
    for (Attempt = 0; Attempt < 20000; Attempt++) {
      LineStatus = MmioRead32 (UART_STATUS);
      if ((LineStatus & (BIT6 | BIT0)) == (BIT6 | BIT0)) {
        break;
      }
    }
    if (Attempt == 20000) {
      Status = RETURN_TIMEOUT;
    } else {
      UINT8 Received = (UINT8)MmioRead32 (UART_DATA);
      if (Received != Pattern[Index] || (LineStatus & 0x1E) != 0) {
        Status = RETURN_DEVICE_ERROR;
      }
    }
  }

  MmioWrite32 (UART_MCR, ModemControl);
  return MmioRead32 (UART_MCR) == ModemControl ? Status : RETURN_DEVICE_ERROR;
}
#endif

RETURN_STATUS EFIAPI
SerialPortInitialize (VOID)
{
  return RETURN_SUCCESS;
}

UINTN EFIAPI
SerialPortWrite (IN UINT8 *Buffer, IN UINTN NumberOfBytes)
{
  UINTN Index;
  UINTN Attempts;

#if !TB375FC_QEMU
  if ((MmioRead32 (UART_LCR) & (BIT7 | BIT6)) != 0) {
    return 0;
  }
#endif
  for (Index = 0; Index < NumberOfBytes; Index++) {
    for (Attempts = 0; Attempts < 10000; Attempts++) {
      if ((MmioRead32 (UART_STATUS) & TX_MASK) == TX_READY) {
        break;
      }
    }

    if (Attempts == 10000) {
      break;
    }

    MmioWrite32 (UART_DATA, Buffer[Index]);
  }

  return Index;
}

UINTN EFIAPI
SerialPortRead (OUT UINT8 *Buffer, IN UINTN NumberOfBytes)
{
  return 0;
}

BOOLEAN EFIAPI
SerialPortPoll (VOID)
{
  return FALSE;
}

RETURN_STATUS EFIAPI
SerialPortSetControl (IN UINT32 Control)
{
  return RETURN_UNSUPPORTED;
}

RETURN_STATUS EFIAPI
SerialPortGetControl (OUT UINT32 *Control)
{
  return RETURN_UNSUPPORTED;
}

RETURN_STATUS EFIAPI
SerialPortSetAttributes (
  IN OUT UINT64 *BaudRate,
  IN OUT UINT32 *ReceiveFifoDepth,
  IN OUT UINT32 *Timeout,
  IN OUT EFI_PARITY_TYPE *Parity,
  IN OUT UINT8 *DataBits,
  IN OUT EFI_STOP_BITS_TYPE *StopBits
  )
{
  return RETURN_UNSUPPORTED;
}
