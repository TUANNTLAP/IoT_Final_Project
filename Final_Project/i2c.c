/***************************************************************************//**
 * @file i2c.c
 * @brief Đọc/ghi thanh ghi qua I2C bằng I2CSPM (I2C Simple Polled Master).
 ******************************************************************************/
#include "i2c.h"
#include "sl_i2cspm.h"
#include "sl_i2cspm_instances.h"

I2C_TransferReturn_TypeDef i2c_write_register(uint8_t addr, uint8_t reg,
                                              uint8_t value)
{
  I2C_TransferSeq_TypeDef seq;
  uint8_t tx[2] = { reg, value };

  seq.addr        = (uint16_t)(addr << 1);   // I2CSPM dùng địa chỉ 8-bit
  seq.flags       = I2C_FLAG_WRITE;
  seq.buf[0].data = tx;
  seq.buf[0].len  = sizeof(tx);
  seq.buf[1].data = NULL;
  seq.buf[1].len  = 0;

  return I2CSPM_Transfer(APP_I2C_INSTANCE, &seq);
}

I2C_TransferReturn_TypeDef i2c_read_registers(uint8_t addr, uint8_t reg,
                                              uint8_t *data, size_t len)
{
  I2C_TransferSeq_TypeDef seq;
  uint8_t reg_addr = reg;

  if ((data == NULL) || (len == 0u)) {
    return i2cTransferUsageFault;
  }

  // START + W(reg) + REPEATED START + R(len byte) + STOP
  seq.addr        = (uint16_t)(addr << 1);
  seq.flags       = I2C_FLAG_WRITE_READ;
  seq.buf[0].data = &reg_addr;
  seq.buf[0].len  = 1;
  seq.buf[1].data = data;
  seq.buf[1].len  = (uint16_t)len;

  return I2CSPM_Transfer(APP_I2C_INSTANCE, &seq);
}

I2C_TransferReturn_TypeDef i2c_read_register(uint8_t addr, uint8_t reg,
                                             uint8_t *value)
{
  return i2c_read_registers(addr, reg, value, 1u);
}

const char *i2c_status_str(I2C_TransferReturn_TypeDef status)
{
  switch (status) {
    case i2cTransferDone:       return "OK";
    case i2cTransferNack:       return "NACK (sai dia chi / chua noi day)";
    case i2cTransferBusErr:     return "BUS ERROR";
    case i2cTransferArbLost:    return "ARBITRATION LOST";
    case i2cTransferUsageFault: return "USAGE FAULT";
    case i2cTransferSwFault:    return "SW FAULT / TIMEOUT";
    default:                    return "UNKNOWN";
  }
}
