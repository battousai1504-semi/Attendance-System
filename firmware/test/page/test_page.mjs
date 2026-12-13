// A teacher's first setup in a real browser, against the pretend robot.
//   node test_page.mjs [screenshot-folder]
import assert from 'node:assert/strict';
import path from 'node:path';
import { startRobot } from './mock_robot.mjs';
import { openPhone, sleep } from './browser.mjs';

const folder = process.argv[2];
const { robot, url, close } = await startRobot();
const phone = await openPhone(url);
if (!phone) {
  console.log('setup page  SKIPPED (no Chrome found)');
  close();
  process.exit(0);
}
let shots = 0;
const photo = (name) => folder && phone.photo(path.join(folder, `${++shots}-${name}.png`));

try {
  // Step 1: the network list, a wrong password, then the right one.
  await phone.see('Truong TH Kim Dong');
  await photo('networks');
  await phone.tap('Truong TH Kim Dong');
  await phone.type('password', 'sai-mat-khau');
  await phone.tap('Kết nối');
  await phone.see('Mật khẩu Wi-Fi chưa đúng');
  await photo('wrong-password');
  await phone.type('password', 'truonghoc1');
  await phone.tap('Kết nối');

  // Step 2 opens by itself; the robot does the rest after one tap.
  await phone.see('Lý Văn Tèo');
  await photo('first-student');
  await phone.tap('Chụp em này');
  await phone.see('Em nhìn vào robot');
  await photo('countdown');
  await phone.see('đứng gần robot hơn');
  await phone.see('Đã chụp xong Lý Văn Tèo');
  await phone.see('Nguyễn Thị Minh Ánh');

  await phone.tap('Chụp em này');
  await phone.see('Đã chụp xong Nguyễn Thị Minh Ánh');
  await phone.tap('Chụp em này'); // resembles the previous child
  await phone.see('rất giống Nguyễn Thị Minh Ánh');
  await photo('lookalike');
  await phone.tap('Đúng là Vũ Đình Mẫu');
  await phone.see('Đã chụp xong Vũ Đình Mẫu');
  assert.ok(robot.requests.includes('POST /api/capture id=3&force=1'));

  await phone.tap('Em vắng, bỏ qua');
  await phone.see('Còn 1 em vắng');
  await phone.tap('Sang bước 3');

  // Step 3.
  await phone.see('Đã chụp 3 / 4 em');
  await phone.see('giữ nút BOOT');
  await photo('end');
  await phone.tap('Bắt đầu điểm danh');
  await phone.see('Cảm ơn cô');
  assert.equal(robot.finished, true);

  // Nothing may overflow sideways on a phone, and no script errors.
  assert.ok(await phone.run('document.documentElement.scrollWidth <= window.innerWidth'));
  assert.deepEqual(phone.errors, []);

  // Older teachers read this without glasses: no small text, no small buttons.
  const small = await phone.run(`[...document.querySelectorAll('main *')]
    .filter((e) => e.offsetParent && [...e.childNodes].some((n) => n.nodeType === 3 && n.data.trim()))
    .filter((e) => parseFloat(getComputedStyle(e).fontSize) < 15 ||
      (e.matches('.big,.net') && (parseFloat(getComputedStyle(e).fontSize) < 19 || e.offsetHeight < 52)))
    .map((e) => e.innerText + ' ' + getComputedStyle(e).fontSize)`);
  assert.deepEqual(small, []);

  // Coming back for the absent child: straight to step 2, the rest is done.
  robot.finished = false;
  await phone.run('location.reload()');
  await sleep(500);
  await phone.see('Trần Dũng');
  await phone.tap('Danh sách lớp');
  await photo('late-student');
  await phone.tap('1. Lý Văn Tèo');
  await phone.see('Em này đã chụp rồi');
  await phone.see('Chụp lại em này');

  // The phone leaves the robot's network.
  close();
  await phone.see('quét lại mã QR', 30000).catch(async (error) => {
    robot.gone = true;
    throw error;
  });
  console.log('setup page  PASS');
} catch (error) {
  console.error('setup page  FAIL\n' + error.message);
  process.exitCode = 1;
} finally {
  await phone.close();
  close();
}
process.exit();
