%% KOU MKT-308 - PIC16F887 BLDC Thrust Stand System Identification
% Inputs : MKT308_Thrust_Test_Run1.xlsx (Sheet: Test_Verileri)
% Outputs: 1st/2nd order PWM->RPM transfer functions & static c_T * RPM^2 fit

clear; clc; close all;

xlsxFile = 'MKT308_Thrust_Test_Run1.xlsx';
if ~isfile(xlsxFile)
    scriptDir = fileparts(mfilename('fullpath'));
    xlsxFile = fullfile(scriptDir, 'MKT308_Thrust_Test_Run1.xlsx');
end

%% 1) Veriyi Excel'den oku
T = readtable(xlsxFile, 'Sheet', 'Test_Verileri');

Ts  = 0.1;                        % 10 Hz ornekleme (s)
u   = T.PWM_us - 1000;            % Giris: net gaz sinyali (0..1000 us)
rpm = T.RPM;                      % Cikis 1: motor devri (RPM)
thr = T.Thrust_g;                 % Cikis 2: itki (g)

%% 2) Dinamik Sistem Tanimlama: PWM -> RPM (System Identification Toolbox)
data_rpm = iddata(rpm, u, Ts, 'InputName', 'PWM_net', 'OutputName', 'RPM');

sys1 = tfest(data_rpm, 1, 0);     % 1. derece: G(s) = K / (tau*s + 1)
sys2 = tfest(data_rpm, 2, 0);     % 2. derece karsilastirma

figure('Name', 'PWM -> RPM Sistem Tanimlama');
compare(data_rpm, sys1, sys2);
title('PWM -> RPM Sistem Tanimlama (1. ve 2. Derece)');
grid on;

%% 3) Statik Itki Modeli: Thrust = c_T * RPM^2
idx = rpm > 1000;
if nnz(idx) >= 2
    p_ct = polyfit(rpm(idx).^2, thr(idx), 1);   % [c_T, offset]
    fprintf('Tahmini itki katsayisi c_T = %.3e g/RPM^2 (offset = %.2f g)\n', p_ct(1), p_ct(2));

    figure('Name', 'Itki - Devir Karakteristigi');
    plot(rpm(idx), thr(idx), 'o', 'DisplayName', 'Olcum'); hold on;
    r_fit = linspace(min(rpm(idx)), max(rpm(idx)), 100);
    plot(r_fit, polyval(p_ct, r_fit.^2), 'r-', 'LineWidth', 1.5, 'DisplayName', 'c_T * RPM^2');
    xlabel('RPM'); ylabel('Itki (g)'); grid on; legend('Location', 'northwest');
    title('Itki - Devir Karakteristigi');
end
