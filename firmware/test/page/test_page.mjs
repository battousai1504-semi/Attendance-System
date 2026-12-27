// The setup page in a real browser, against the pretend robot. The scenes run
// side by side, each with its own robot and phone.
//   node test_page.mjs [screenshot-folder]
import assert from 'node:assert/strict';
import path from 'node:path';
import { startRobot } from './mock_robot.mjs';
import { openPhone } from './browser.mjs';
import { audit } from '../../../web/test/audit.mjs';

const folder = process.argv[2];

const scenes = {
  async 'Wi-Fi'({ phone, look }) {
    // iPhones before iOS 16 do not have this function.
    await phone.run('delete AbortSignal.timeout');

    // The network list, a wrong password, then the right one.
    await phone.see('Truong TH Kim Dong');
    await look('networks');
    await phone.tap('Truong TH Kim Dong');
    await phone.type('password', 'sai-mat-khau');
    await phone.tap('Kết nối');
    await phone.see('Mật khẩu Wi-Fi chưa đúng');
    await look('wrong-password');
    await phone.type('password', 'truonghoc1');
    await phone.tap('Kết nối');

    await phone.see('Lý Văn Tèo'); // step 2 opens by itself
  },

  // The robot does the rest after one tap.
  async 'taking photos'({ phone, robot, look }) {
    await phone.see('Lý Văn Tèo');
    await look('first-student');
    await phone.tap('Chụp em này');
    await phone.see('Em nhìn vào robot');
    await look('countdown');
    await phone.see('đứng gần robot hơn');
    await phone.see('Đã chụp xong Lý Văn Tèo');
    await phone.see('Nguyễn Thị Minh Ánh');

    await phone.tap('Chụp em này');
    await phone.see('Đã chụp xong Nguyễn Thị Minh Ánh');
    await phone.tap('Chụp em này'); // resembles the previous child
    await phone.see('rất giống Nguyễn Thị Minh Ánh');
    await look('lookalike');
    await phone.tap('Đúng là Vũ Đình Mẫu');
    await phone.see('Đã chụp xong Vũ Đình Mẫu');
    assert.ok(robot.requests.includes('POST /api/capture id=3&force=1'));

    await phone.tap('Em vắng, bỏ qua');
    await phone.see('Còn 1 em vắng');
    await phone.tap('Sang bước 3');
    await phone.see('Đã chụp 3 / 4 em');
  },

  async 'finishing'({ phone, robot, look }) {
    await phone.see('Trần Dũng');
    await phone.tap('3. Xong');
    await phone.see('Đã chụp 3 / 4 em');
    await phone.see('giữ nút BOOT');
    await look('end');
    await phone.tap('Bắt đầu điểm danh');
    await phone.see('Cảm ơn cô');
    await look('thanks');
    assert.equal(robot.finished, true);
  },

  // Coming back for the absent child: straight to step 2, the rest is done.
  async 'late child'({ phone, robot, look }) {
    await phone.see('Trần Dũng');
    await phone.tap('Danh sách lớp');
    await look('late-child');
    await phone.tap('1. Lý Văn Tèo');
    await phone.see('Em này đã chụp rồi');
    await phone.see('Chụp lại em này');
    await phone.tap('1. Wi-Fi');
    await phone.see('Robot đang dùng Wi-Fi');
    await look('wifi-settled');
    await phone.tap('Dành cho người lắp đặt');
    await phone.see('Xóa toàn bộ khuôn mặt');
    await look('installer');
    // A robot that does not know its server yet asks for it.
    await phone.tap('Đổi thông tin máy chủ');
    await phone.see('Quan net');
    await phone.tap('Quan net');
    await phone.see('Khóa bí mật');
    await look('server-settings');
    assert.equal(robot.requests.length, 0);
  },

  async 'phone leaves the robot'({ phone, look, close }) {
    await phone.see('Trần Dũng');
    await phone.run('((wait) => { window.setTimeout = (f, ms) => wait(f, ms / 10); })(setTimeout)');
    close();
    await phone.see('quét lại mã QR', 20000);
    await look('lost');
  },
};
const robots = { // how many children each scene's robot already knows
  'taking photos': 0, 'finishing': 3, 'late child': 3, 'phone leaves the robot': 3,
};
const settled = (known) => ({
  online: true, ssid: 'Truong TH Kim Dong',
  students: ['Lý Văn Tèo', 'Nguyễn Thị Minh Ánh', 'Vũ Đình Mẫu', 'Trần Dũng']
    .map((name, i) => ({ id: i + 1, name, class: '5A1', photos: i < known ? 3 : 0 })),
});

async function play([name, scene]) {
  const { robot, url, close } = await startRobot(name in robots ? settled(robots[name]) : {});
  const phone = await openPhone(url);
  if (!phone) { close(); return 'SKIPPED (no Chrome found)'; }
  // Every screen must be readable without glasses.
  const look = async (screen) => {
    if (folder) await phone.photo(path.join(folder, `setup-${screen}.png`));
    assert.deepEqual(await phone.run(audit), [], `hard to read: ${screen}`);
  };
  try {
    await scene({ phone, robot, look, close });
    assert.deepEqual(phone.errors, []);
    return 'PASS';
  } catch (error) {
    process.exitCode = 1;
    return 'FAIL\n' + error.message;
  } finally {
    await phone.close();
    close();
  }
}
await Promise.all(Object.entries(scenes).map(async (scene) => {
  console.log(`setup page, ${scene[0]}  ${await play(scene)}`);
}));
process.exit();
